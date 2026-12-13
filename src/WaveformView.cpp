#include "WaveformView.h"
#include "Palette.h"
#include <cmath>
#include "I18n.h"

WaveformView::WaveformView (AudioEngine& e) : eng (e)
{
    addAndMakeVisible (hbar);
    hbar.setAutoHide (false);
    hbar.addListener (this);
    hbar.setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff8a7dff));
    hbar.setColour (juce::ScrollBar::trackColourId, juce::Colour (0xff15121f));
    startTimerHz (30);
}

void WaveformView::resized()
{
    hbar.setBounds (getLocalBounds().removeFromBottom (kBarH));
    if (fitMode) zoomToFit();
    updateScrollBar();
}

void WaveformView::updateScrollBar()
{
    const double len = (double) juce::jmax ((juce::int64) 1, eng.getLengthSamples());
    const double vis = getWidth() * spp;
    hbar.setRangeLimits (0.0, juce::jmax (len, viewStart + vis), juce::dontSendNotification);
    hbar.setCurrentRange (viewStart, vis, juce::dontSendNotification);
    hbar.setSingleStepSize (vis * 0.05);
}

void WaveformView::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    fitMode = false; if (eng.isPlaying()) followPaused = true;   // rolou na mao: para de seguir o cursor
    viewStart = juce::jmax (0.0, newRangeStart);
    repaint();
}

void WaveformView::scrollByScreens (double f)
{
    const double vis = getWidth() * spp;
    const double len = (double) eng.getLengthSamples();
    fitMode = false; if (eng.isPlaying()) followPaused = true;   // rolou na mao: para de seguir o cursor
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, len - vis), viewStart + f * vis);
    updateScrollBar();
    repaint();
}

void WaveformView::timerCallback()
{
    syncPeaks();
    updateScrollBar();
    // segue o cursor tocando
    // volta a seguir quando o play comeca de novo (ou em "Ver tudo")
    if (eng.isPlaying() && ! wasPlayingFollow) followPaused = false;
    wasPlayingFollow = eng.isPlaying();
    if (eng.isPlaying() && ! followPaused)
    {
        const double p = eng.getPositionSeconds() * eng.getSampleRate();
        const double w = getWidth() * spp;
        if (p > viewStart + w * 0.9 || p < viewStart)
            viewStart = juce::jmax (0.0, p - w * 0.1);
    }
    repaint();
}

// musica/gravacao/instrumentos mudaram: refaz os picos (e, se a musica e nova, mostra ela inteira)
void WaveformView::syncPeaks()
{
    if (eng.takeVersion != seenTake || eng.backingVersion != seenBacking || eng.stemsVersion != seenStemsV
        || (int) sMin.size() != eng.getNumStems())
    {
        const bool firstBacking = eng.backingVersion != seenBacking;
        rebuildPeaks();
        if (firstBacking) zoomToFit();
    }
}

void WaveformView::rebuildPeaks()
{
    seenTake = eng.takeVersion;
    seenBacking = eng.backingVersion;
    const auto& b = eng.getBacking();
    const int n = b.getNumSamples();
    bMono.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
        bMono[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
    auto build = [] (const float* d, juce::int64 len, std::vector<float>& mn, std::vector<float>& mx)
    {
        const size_t blocks = (size_t) ((len + PK - 1) / PK);
        mn.assign (blocks, 0.0f); mx.assign (blocks, 0.0f);
        for (size_t k = 0; k < blocks; ++k)
        {
            float lo = 0, hi = 0;
            const juce::int64 a = (juce::int64) k * PK, e = juce::jmin (len, a + PK);
            for (juce::int64 i = a; i < e; ++i) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
            mn[k] = lo; mx[k] = hi;
        }
    };
    build (bMono.data(), n, bMin, bMax);
    seenStemsV = eng.stemsVersion;
    sMin.clear(); sMax.clear();
    for (int s = 0; s < eng.getNumStems(); ++s)
    {
        auto& st = eng.getStem (s);
        const size_t blocks = (size_t) ((st.len + PK - 1) / PK);
        std::vector<float> mn (blocks, 0.0f), mx (blocks, 0.0f);
        for (size_t k = 0; k < blocks; ++k)
        {
            float lo = 0, hi = 0;
            const juce::int64 a = (juce::int64) k * PK, e = juce::jmin (st.len, a + PK);
            for (juce::int64 i = a; i < e; ++i)
            {
                const float v = 0.5f * (st.lr[(size_t) i * 2] + st.lr[(size_t) i * 2 + 1]) / 32767.0f;
                lo = juce::jmin (lo, v); hi = juce::jmax (hi, v);
            }
            mn[k] = lo; mx[k] = hi;
        }
        sMin.push_back (std::move (mn)); sMax.push_back (std::move (mx));
    }
    const auto& t = eng.getTake();
    build (t.data(), (juce::int64) t.size(), tMin, tMax);
}

void WaveformView::zoomToFit()
{
    const auto len = juce::jmax ((juce::int64) 1, eng.getLengthSamples());
    spp = juce::jmax (0.05, (double) len / juce::jmax (1, getWidth()));
    viewStart = 0;
    fitMode = true;
    followPaused = false;
    repaint();
}

void WaveformView::zoomBy (double factor, float anchorX)
{
    fitMode = false;
    const double anchor = viewStart + anchorX * spp;
    const double maxSpp = juce::jmax (1.0, (double) eng.getLengthSamples() / juce::jmax (1, getWidth()) * 1.2);
    spp = juce::jlimit (0.05, maxSpp, spp * factor);   // 0,05 amostra/pixel = 20 pixels por amostra
    viewStart = juce::jmax (0.0, anchor - anchorX * spp);
    updateScrollBar();
    repaint();
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > 0 ? w.deltaX : w.deltaY;
        fitMode = false; if (eng.isPlaying()) followPaused = true;   // rolou na mao: para de seguir o cursor
        viewStart = juce::jmax (0.0, viewStart - d * getWidth() * 0.5 * spp);
        repaint();
    }
    else
        zoomBy (w.deltaY > 0 ? 0.8 : 1.25, (float) e.x);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown() || e.mods.isAltDown())
    {
        panning = true;
        panLastX = (float) e.x;
        return;
    }
    if (e.mods.isPopupMenu()) { showMenu (e); return; }
    dragging = false;
    if (overMarker (e))
    {
        movingMarker = true;
        setMarkerAt ((float) e.x);
        return;
    }
    dragAnchor = juce::jmax ((juce::int64) 0, xToSample ((float) e.x));
}

void WaveformView::setMarkerAt (float x)
{
    eng.cursorSec = (double) juce::jmax ((juce::int64) 0, xToSample (x)) / eng.getSampleRate();
    if (! eng.isPlaying()) eng.setPositionSeconds (eng.cursorSec);   // tocando: a musica segue onde esta
    repaint();
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    hoverX = (float) e.x;
    setMouseCursor (overMarker (e) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void WaveformView::mouseExit (const juce::MouseEvent&)
{
    hoverX = -1.0f;
    repaint();
}

void WaveformView::showMenu (const juce::MouseEvent& e)
{
    const float x = (float) e.x;
    juce::PopupMenu m;
    m.addItem (1, TRANS ("Colocar a marcacao aqui"));
    m.addItem (2, TRANS ("Marcacao no inicio da musica"));
    if (hasSelection()) m.addItem (3, TRANS ("Marcacao no comeco do trecho selecionado"));
    m.addSeparator();
    if (onAddToMedley)
        m.addItem (5, hasSelection() ? juce::String (TRANS ("Adicionar este trecho ao medley"))
                                     : juce::String (TRANS ("Adicionar ao medley (arraste na onda para escolher o trecho)")), hasSelection());
    m.addItem (4, TRANS ("Ver a musica inteira"));
    juce::Component::SafePointer<WaveformView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, x] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->setMarkerAt (x);
        else if (r == 2) safe->setMarkerAt (safe->sampleToX (0.0));
        else if (r == 3) safe->setMarkerAt (safe->sampleToX ((double) safe->selA));
        else if (r == 4) safe->zoomToFit();
        else if (r == 5 && safe->onAddToMedley && safe->hasSelection())
            safe->onAddToMedley ((double) safe->selA / safe->eng.getSampleRate(), (double) safe->selB / safe->eng.getSampleRate());
    });
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (panning)
    {
        viewStart = juce::jmax (0.0, viewStart - (e.x - panLastX) * spp);
        panLastX = (float) e.x;
        repaint();
        return;
    }
    if (movingMarker)
    {
        hoverX = (float) juce::jlimit (0, getWidth(), e.x);
        setMarkerAt (hoverX);
        return;
    }
    if (e.getDistanceFromDragStart() < 3) return;
    dragging = true;
    const auto s = juce::jmax ((juce::int64) 0, xToSample ((float) e.x));
    selA = juce::jmin (dragAnchor, s);
    selB = juce::jmax (dragAnchor, s);
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    if (panning) { panning = false; return; }
    if (movingMarker) { movingMarker = false; return; }
    if (e.mods.isPopupMenu()) return;
    if (! dragging)
    {
        clearSelection();
        // clique = nova marcacao (o play comeca daqui e volta para ca ao parar)
        setMarkerAt ((float) e.x);
    }
    dragging = false;
}

void WaveformView::drawLane (juce::Graphics& g, juce::Rectangle<int> r, const std::function<float (juce::int64)>& data, juce::int64 len,
                             const std::vector<float>& pkMin, const std::vector<float>& pkMax, juce::Colour col)
{
    g.setColour (juce::Colour (0xff1b1b22));
    g.fillRect (r);
    g.setColour (juce::Colour (0xff33333d));
    g.drawHorizontalLine (r.getCentreY(), (float) r.getX(), (float) r.getRight());
    if (len <= 0) return;
    const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.48f;
    g.setColour (col);

    if (spp < 1.0)
    {   // zoom maximo: desenha cada amostra (linha + ponto)
        juce::Path p;
        bool started = false;
        const juce::int64 a = juce::jmax ((juce::int64) 0, (juce::int64) viewStart);
        const juce::int64 e = juce::jmin (len, (juce::int64) (viewStart + r.getWidth() * spp) + 2);
        for (juce::int64 i = a; i < e; ++i)
        {
            const float x = sampleToX ((double) i), y = mid - data (i) * h;
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
            if (spp < 0.25) g.fillEllipse (x - 2, y - 2, 4, 4);
        }
        g.strokePath (p, juce::PathStrokeType (1.5f));
        return;
    }
    for (int x = 0; x < r.getWidth(); ++x)
    {
        const juce::int64 a = (juce::int64) (viewStart + x * spp), e = (juce::int64) (viewStart + (x + 1) * spp);
        if (a >= len) break;
        float lo = 0, hi = 0;
        if (spp >= PK * 2)
        {
            for (juce::int64 k = a / PK; k <= juce::jmin ((len - 1) / PK, e / PK); ++k)
            { lo = juce::jmin (lo, pkMin[(size_t) k]); hi = juce::jmax (hi, pkMax[(size_t) k]); }
        }
        else
            for (juce::int64 i = a; i < juce::jmin (len, juce::jmax (a + 1, e)); ++i)
            { const float v = data (i); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        g.drawVerticalLine (r.getX() + x, mid - hi * h, mid - lo * h + 1);
    }
}

void WaveformView::drawRuler (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (juce::Colour (0xff15151a));
    g.fillRect (r);
    const double sr = eng.getSampleRate();
    const double secPerPx = spp / sr;
    // escolhe um passo "redondo" entre marcas: de 10 us a 60 s
    const double steps[] = { 0.00001, 0.00005, 0.0001, 0.0005, 0.001, 0.005, 0.01, 0.05, 0.1, 0.5, 1, 5, 10, 30, 60 };
    double step = 60;
    for (double s : steps) if (s / secPerPx >= 80) { step = s; break; }
    const double t0 = viewStart / sr, t1 = (viewStart + r.getWidth() * spp) / sr;
    g.setFont (juce::FontOptions (11.0f));
    for (double t = std::floor (t0 / step) * step; t <= t1; t += step)
    {
        const float x = sampleToX (t * sr);
        g.setColour (juce::Colour (0xff55556a));
        g.drawVerticalLine ((int) x, (float) r.getY() + 10, (float) r.getBottom());
        juce::String lab;
        if (step >= 1) lab = juce::String ((int) (t / 60)) + ":" + juce::String ((int) std::fmod (t, 60)).paddedLeft ('0', 2);
        else if (step >= 0.001) lab = juce::String (t, 3) + " s";
        else lab = juce::String (t * 1000.0, 3) + " ms";
        g.setColour (juce::Colour (0xffa0a0b0));
        g.drawText (lab, (int) x + 3, r.getY(), 90, 12, juce::Justification::left);
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedBottom (kBarH);
    {   // faixa de informacoes da musica: tom, escala e BPM
        auto info = r.removeFromTop (22);
        g.setColour (juce::Colour (0xff15151a));
        g.fillRect (info);
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (eng.backingName, info.reduced (8, 0), juce::Justification::centredLeft);
        if (eng.musicInfo.isNotEmpty())
        {
            g.setColour (juce::Colour (0xfff0a030));
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (eng.musicInfo, info.reduced (8, 0), juce::Justification::centredRight);
        }
    }
    drawRuler (g, r.removeFromTop (18));
    // instrumentos mudaram (juntar, abrir outra musica): refaz os picos antes de desenhar,
    // senao desenharia um instrumento que ja nao existe
    syncPeaks();
    const int nst = juce::jmin ((int) sMin.size(), eng.getNumStems());
    const int laneH = nst > 0 ? (int) (r.getHeight() * 0.68) : r.getHeight() / 2;
    auto top = r.removeFromTop (laneH).reduced (0, 2), bot = r.reduced (0, 2);

    if (nst > 0)
    {
        auto area = top;
        const int h = area.getHeight() / nst;
        for (int s = 0; s < nst; ++s)
        {
            auto& st = eng.getStem (s);
            auto lane = (s == nst - 1 ? area : area.removeFromTop (h)).reduced (0, 1);
            const bool on = ! st.mute.load();
            const auto col = palette::forInstrument (st.name).withAlpha (on ? 1.0f : 0.22f);
            const auto* lr = st.lr.data();
            drawLane (g, lane, [lr] (juce::int64 i) { return 0.5f * (lr[i * 2] + lr[i * 2 + 1]) / 32767.0f; },
                      st.len, sMin[(size_t) s], sMax[(size_t) s], col);
            g.setColour (col.withAlpha (on ? 1.0f : 0.5f));
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (TRANS (st.name).toUpperCase() + (on ? juce::String() : TRANS ("  (desligado)")), lane.reduced (6, 1), juce::Justification::topLeft);
        }
    }
    else
    {
        const auto* bm = bMono.data();
        drawLane (g, top, [bm] (juce::int64 i) { return bm[i]; }, (juce::int64) bMono.size(), bMin, bMax, juce::Colour (0xff5d7fa8));
    }
    const auto& t = eng.getTake();
    const auto* td = t.data();
    drawLane (g, bot, [td] (juce::int64 i) { return td[i]; }, (juce::int64) t.size(), tMin, tMax, palette::forInstrument (takeInstrument));

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    if (nst == 0) g.drawText (TRANS ("MUSICA"), top.reduced (6, 2), juce::Justification::topLeft);

    g.setColour (palette::forInstrument (takeInstrument));
    g.drawText (tr ("MINHA GRAVACAO - %1 (som limpo; o timbre e aplicado por cima)", TRANS (takeInstrument).toUpperCase()), bot.reduced (6, 2), juce::Justification::topLeft);

    if (hasSelection())
    {
        const float x0 = sampleToX ((double) selA), x1 = sampleToX ((double) selB);
        g.setColour (juce::Colour (0x334da6ff));
        g.fillRect (x0, 40.0f, x1 - x0, (float) getHeight() - 40);
        g.setColour (juce::Colour (0xff4da6ff));
        g.drawVerticalLine ((int) x0, 40.0f, (float) getHeight());
        g.drawVerticalLine ((int) x1, 40.0f, (float) getHeight());
    }

    // marcacao: linha laranja tracejada com bandeirinha no topo (para onde a musica volta ao parar)
    {
        const float mx = sampleToX (eng.cursorSec * eng.getSampleRate());
        if (mx >= -6 && mx <= getWidth() + 6)
        {
            const juce::Colour mc (0xffff9100);
            g.setColour (mc.withAlpha (0.55f));
            const float dash[] = { 5.0f, 4.0f };
            g.drawDashedLine (juce::Line<float> (mx, 0.0f, mx, (float) getHeight()), dash, 2, 1.5f);
            juce::Path flag;
            flag.addTriangle (mx, 0.0f, mx + 11.0f, 0.0f, mx, 11.0f);
            g.setColour (mc);
            g.fillPath (flag);
        }
    }
    // mouse em cima da onda: linha fininha + o tempo daquele ponto (arrastando a marcacao: em laranja)
    if (hoverX >= 0.0f)
    {
        const double sec = (double) juce::jmax ((juce::int64) 0, xToSample (hoverX)) / eng.getSampleRate();
        const juce::String tt = (movingMarker ? juce::String (TRANS ("marcacao  ")) : juce::String()) + juce::String ((int) (sec / 60)) + ":"
                                + juce::String (std::fmod (sec, 60.0), 3).paddedLeft ('0', 6);
        const juce::Colour hc = movingMarker ? juce::Colour (0xffff9100) : juce::Colours::white;
        if (! movingMarker)
        {
            g.setColour (hc.withAlpha (0.25f));
            g.drawVerticalLine ((int) hoverX, 40.0f, (float) getHeight());
        }
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        const float w = (float) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), tt) + 12.0f;
        const float bx = juce::jlimit (0.0f, (float) getWidth() - w, hoverX + 8.0f);
        const juce::Rectangle<float> tag (bx, 42.0f, w, 18.0f);
        g.setColour (juce::Colour (0xee0d0b16));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (hc.withAlpha (0.9f));
        g.drawRoundedRectangle (tag, 4.0f, 1.0f);
        g.drawText (tt, tag, juce::Justification::centred);
    }
    const float px = sampleToX (eng.getPositionSeconds() * eng.getSampleRate());
    g.setColour (eng.isRecording() ? juce::Colours::red : juce::Colours::white);
    g.drawVerticalLine ((int) px, 0.0f, (float) getHeight());

    // painel de progresso no meio (carregando / analisando), no estilo "renderizando" do Reaper
    if (const float fr = eng.busyFraction.load(); fr >= 0.0f)
    {
        auto box = getLocalBounds().withSizeKeepingCentre (juce::jmin (520, getWidth() - 40), 120).toFloat();
        g.setColour (juce::Colour (0xee0d0b16));
        g.fillRoundedRectangle (box, 12.0f);
        g.setGradientFill (palette::titleGradient (box.getX(), box.getRight(), 0));
        g.drawRoundedRectangle (box, 12.0f, 2.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (TRANS (eng.busyTitle), box.removeFromTop (44).reduced (16, 0), juce::Justification::centredBottom);
        auto track = box.removeFromTop (30).reduced (24, 8);
        g.setColour (juce::Colour (0xff1d1a30));
        g.fillRoundedRectangle (track, 7.0f);
        g.setGradientFill (palette::titleGradient (track.getX(), track.getRight(), 0));
        if (fr <= 1.0f)
            g.fillRoundedRectangle (track.withWidth (juce::jmax (14.0f, track.getWidth() * fr)), 7.0f);
        else
        {   // sem porcentagem: um bloco que vai e volta
            const double ph = std::fmod (juce::Time::getMillisecondCounterHiRes() / 900.0, 2.0);
            const float w = track.getWidth() * 0.28f, x = (float) (ph < 1 ? ph : 2 - ph) * (track.getWidth() - w);
            g.fillRoundedRectangle (track.withX (track.getX() + x).withWidth (w), 7.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (TRANS (eng.busyDetail), box.reduced (16, 0), juce::Justification::centredTop);
    }

    // escala atual do zoom
    juce::String z = spp >= 1 ? juce::String (spp, spp < 10 ? 1 : 0) + TRANS (" amostras por pixel")
                              : juce::String (1.0 / spp, 1) + TRANS (" pixels por amostra");
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (tr ("Zoom: %1  (roda do mouse ou setas cima/baixo = zoom | barra embaixo, Shift+roda ou setas = rolar)", z), getLocalBounds().withTrimmedBottom (kBarH).removeFromBottom (16).reduced (6, 0),
                juce::Justification::right);
}
