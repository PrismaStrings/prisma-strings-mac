#include "FretboardView.h"
#include "Palette.h"
#include "I18n.h"

static const juce::Colour kPanel (0xff18152a), kText (0xffffffff);

static const char* kNomes[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
static const char* kLetras[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

Tablature Tablature::load (const juce::File& json)
{
    Tablature t;
    auto v = juce::JSON::parse (json);
    if (auto* c = v["cordas"].getArray())
        for (auto& x : *c) t.cordas.push_back ((int) x);
    if (auto* n = v["notas"].getArray())
        for (auto& x : *n)
        {
            TabNote k;
            k.t = (double) x["t"]; k.fim = (double) x["fim"];
            k.corda = (int) x["corda"]; k.casa = (int) x["casa"]; k.midi = (int) x["midi"];
            if (k.corda >= 0 && k.corda < (int) t.cordas.size()) t.notas.push_back (k);
        }
    std::sort (t.notas.begin(), t.notas.end(), [] (auto& a, auto& b) { return a.t < b.t; });
    if (v.hasProperty ("instrumento")) t.instrumento = v["instrumento"].toString();
    return t;
}

FretboardView::FretboardView (AudioEngine& e) : eng (e)
{
    addChildComponent (btnGen);
    btnGen.onClick = [this] { if (onGenerate) onGenerate(); };
    btnGen.getProperties().set ("glow", (juce::int64) palette::forInstrument ("baixo").getARGB());
    setOpaque (true);

    addAndMakeVisible (btnInstr);
    btnInstr.setTooltip (TRANS ("Trocar o instrumento: baixo, guitarra, violao, cavaquinho, violino... e quantas cordas."));
    btnInstr.onClick = [this] { pickInstrument(); };
    addAndMakeVisible (btnClose);
    btnClose.setTooltip (TRANS ("Fechar o braco e a tablatura (abre de novo no botao Braco / Tab)."));
    btnClose.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3358));
    btnClose.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    btnClose.onClick = [this] { if (onClose) onClose(); };
    updateGenText();
}

void FretboardView::showMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (TRANS ("Tablatura") + " - " + TRANS (tabInstruments()[(size_t) instr].nome));
    m.addItem (1, TRANS ("Trocar o instrumento..."));
    m.addItem (2, tab.valid() ? TRANS ("Escrever a tablatura de novo") : TRANS ("Gerar a tablatura"), (bool) onGenerate);
    m.addSeparator();
    m.addItem (3, TRANS ("Fechar o braco e a tablatura"));
    juce::Component::SafePointer<FretboardView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->pickInstrument();
        else if (r == 2 && safe->onGenerate) safe->onGenerate();
        else if (r == 3 && safe->onClose) safe->onClose();
    });
}

void FretboardView::pickInstrument()
{
    const auto& v = tabInstruments();
    juce::StringArray familias, mostra;
    for (auto& ins : v) familias.addIfNotAlreadyThere (ins.familia);
    for (auto& f : familias) mostra.add (TRANS (f));
    auto* w = new juce::AlertWindow (TRANS ("Tablatura"), TRANS ("Qual instrumento voce toca?"), juce::MessageBoxIconType::QuestionIcon, this);
    w->addComboBox ("familia", mostra);
    if (auto* c = w->getComboBoxComponent ("familia"))
        c->setSelectedItemIndex (juce::jmax (0, familias.indexOf (v[(size_t) instr].familia)), juce::dontSendNotification);
    w->addButton (TRANS ("Continuar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (TRANS ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FretboardView> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, familias] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        const auto fam = familias[w->getComboBoxComponent ("familia")->getSelectedItemIndex()];
        safe->askStrings (fam);
    }), true);
}

void FretboardView::askStrings (const juce::String& familia)
{
    const auto& v = tabInstruments();
    std::vector<int> ids;
    juce::StringArray ops;   // opcoes ja traduzidas
    for (int i = 0; i < (int) v.size(); ++i)
        if (familia == v[(size_t) i].familia) { ids.push_back (i); ops.add (TRANS (v[(size_t) i].opcao)); }
    if (ids.empty()) return;
    auto choose = [this] (int i)
    {
        setInstrument (i);
        if (onInstrumentChanged) onInstrumentChanged (instr);
    };
    if (ids.size() == 1) { choose (ids[0]); return; }
    auto* w = new juce::AlertWindow (TRANS ("Tablatura") + " - " + TRANS (familia), tr ("Quantas cordas tem o seu %1?", TRANS (familia).toLowerCase()),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addComboBox ("cordas", ops);
    const auto it = std::find (ids.begin(), ids.end(), instr);
    if (auto* c = w->getComboBoxComponent ("cordas"))
        c->setSelectedItemIndex (it != ids.end() ? (int) std::distance (ids.begin(), it) : 0, juce::dontSendNotification);
    w->addButton (TRANS ("Pronto"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (TRANS ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FretboardView> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, ids, choose] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        choose (ids[(size_t) juce::jmax (0, w->getComboBoxComponent ("cordas")->getSelectedItemIndex())]);
    }), true);
}

void FretboardView::updateGenText()
{
    const auto& ins = tabInstruments()[(size_t) getInstrument()];
    btnInstr.setButtonText (tr ("%1  (trocar)", TRANS (ins.nome)));
    btnInstr.getProperties().set ("glow", (juce::int64) palette::forInstrument (ins.nome).getARGB());
    btnGen.setButtonText (tr ("Gerar tablatura: %1", TRANS (ins.nome).toLowerCase()));
    btnGen.getProperties().set ("glow", (juce::int64) palette::forInstrument (ins.nome).getARGB());
    btnGen.repaint();
}

void FretboardView::setTab (Tablature t)
{
    tab = std::move (t);
    maxFret = 12;
    for (auto& n : tab.notas) maxFret = juce::jmax (maxFret, n.casa + 2);
    maxFret = juce::jmin (maxFret, 24);
    message.clear();
    btnGen.setVisible (false);
    repaint();
}

void FretboardView::setCanGenerate (bool can, const juce::String& why)
{
    btnGen.setVisible (can && ! tab.valid());
    btnGen.setTooltip (why);
    if (! tab.valid()) message = why;
    repaint();
}

void FretboardView::visibilityChanged()
{
    if (isVisible()) startTimerHz (40); else stopTimer();
}

void FretboardView::timerCallback()
{
    const double now = eng.getPositionSeconds();
    if (now != lastNow) { lastNow = now; repaint(); }
}

void FretboardView::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    btnClose.setBounds (r.getRight() - 28, r.getY() - 2, 28, 24);
    btnInstr.setBounds (r.getRight() - 274, r.getY() - 2, 240, 24);
    r.removeFromTop (22);                                 // titulo / nota atual
    neckArea = r.removeFromTop ((int) (r.getHeight() * 0.58f));
    r.removeFromTop (6);
    tabArea = r;
    btnGen.setBounds (getLocalBounds().withSizeKeepingCentre (240, 34).translated (0, 10));
}

void FretboardView::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    // clicar numa nota da tablatura leva a musica para ela
    if (! tab.valid() || ! tabArea.contains (e.getPosition()) || eng.isPlaying()) return;
    const double pxPerSec = 170.0, now = eng.getPositionSeconds();
    const float headX = (float) tabArea.getX() + tabArea.getWidth() * 0.22f;
    eng.cursorSec = juce::jmax (0.0, now + (e.position.x - headX) / pxPerSec);
    eng.setPositionSeconds (eng.cursorSec);
}

float FretboardView::fretX (int fret, juce::Rectangle<float> neck) const
{
    // espacamento real de traste (2^(-n/12)), normalizado para caber o braco todo
    const float nutW = 46.0f;                             // espaco das cordas soltas
    const auto d = [] (float n) { return 1.0f - std::pow (2.0f, -n / 12.0f); };
    const float full = d ((float) maxFret + 0.5f);
    return neck.getX() + nutW + (neck.getWidth() - nutW) * d ((float) fret) / full;
}

float FretboardView::stringY (int corda, juce::Rectangle<float> neck) const
{
    const int n = juce::jmax (1, (int) tab.cordas.size());
    const float pad = neck.getHeight() * 0.12f;
    const float step = (neck.getHeight() - 2 * pad) / juce::jmax (1, n - 1);
    return neck.getBottom() - pad - corda * step;          // corda mais grave embaixo, como na tablatura
}

int FretboardView::currentIndex (double now) const
{
    auto it = std::upper_bound (tab.notas.begin(), tab.notas.end(), now, [] (double t, const TabNote& n) { return t < n.t; });
    if (it == tab.notas.begin()) return -1;
    const int i = (int) std::distance (tab.notas.begin(), it) - 1;
    const auto& n = tab.notas[(size_t) i];
    return now <= juce::jmax (n.fim, n.t + 0.12) ? i : -1;
}

int FretboardView::nextIndex (double now) const
{
    auto it = std::upper_bound (tab.notas.begin(), tab.notas.end(), now, [] (double t, const TabNote& n) { return t < n.t; });
    return it == tab.notas.end() ? -1 : (int) std::distance (tab.notas.begin(), it);
}

void FretboardView::paint (juce::Graphics& g)
{
    g.fillAll (kPanel);
    const auto col = palette::forInstrument (tab.instrumento);
    auto head = getLocalBounds().reduced (12, 4).removeFromTop (22).withTrimmedRight (285);   // direita: escolha do instrumento

    if (! tab.valid())
    {
        g.setColour (kText.withAlpha (0.75f));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (TRANS ("BRACO E TABLATURA") + "  -  " + TRANS (tabInstruments()[(size_t) getInstrument()].nome).toUpperCase(),
                    head, juce::Justification::left);
        g.setFont (juce::FontOptions (14.0f));
        g.setColour (kText.withAlpha (0.6f));
        g.drawFittedText (message.isNotEmpty() ? message : juce::String (TRANS ("Abra uma musica separada para ver onde tocar cada nota.")),
                          getLocalBounds().reduced (40, 0).withTrimmedBottom (getHeight() / 2), juce::Justification::centredBottom, 3);
        return;
    }

    const double now = eng.getPositionSeconds();
    const int cur = currentIndex (now), nxt = nextIndex (now);
    const int nStr = (int) tab.cordas.size();
    auto nomeCorda = [&] (int s) { return juce::String (kLetras[tab.cordas[(size_t) s] % 12]); };

    // ---- cabecalho: nota atual ----
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.setColour (col);
    const juce::String titulo = tr ("%1  -  onde tocar", TRANS (tab.instrumento).toUpperCase());
    g.drawText (titulo, head, juce::Justification::left);
    // a nota atual vai logo depois do titulo (titulos compridos nao ficam por baixo dela)
    const auto noteArea = head.withTrimmedLeft ((int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), titulo) + 28);
    const bool cabeAviso = noteArea.getWidth() > 520;
    if (cur >= 0)
    {
        const auto& n = tab.notas[(size_t) cur];
        const juce::String letra = juce::String (kLetras[n.midi % 12]) + juce::String (n.midi / 12 - 1);
        const juce::String nota = i18n::usesSolfege() ? i18n::noteName (n.midi % 12) + " (" + letra + ")" : letra;
        const juce::String txt = nota + "   " + tr ("corda %1, %2", nomeCorda (n.corda),
                                 n.casa == 0 ? TRANS ("solta") : tr (tab.fretless ? "marca %1" : "casa %1", juce::String (n.casa)));
        g.setColour (kText);
        g.drawText (txt, noteArea, juce::Justification::left);
    }
    g.setColour (kText.withAlpha (0.45f));
    g.setFont (juce::FontOptions (12.0f));
    if (cabeAviso) g.drawText (TRANS ("transcricao automatica - pode ter erros"), head, juce::Justification::right);

    // ---- braco ----
    auto neck = neckArea.toFloat();
    const float x0 = fretX (0, neck), x1 = fretX (maxFret, neck);
    const float yTop = stringY (nStr - 1, neck) - 14, yBot = stringY (0, neck) + 14;
    {
        juce::ColourGradient wood (juce::Colour (0xff2b1d14), 0, yTop, juce::Colour (0xff1a110c), 0, yBot, false);
        g.setGradientFill (wood);
        g.fillRoundedRectangle (juce::Rectangle<float> (x0, yTop, x1 - x0, yBot - yTop), 4.0f);
    }
    // marcacoes (bolinhas) 3 5 7 9 12 15 17 19 21 24
    g.setColour (juce::Colour (0xffe8e0d0).withAlpha (0.35f));
    for (int f : { 3, 5, 7, 9, 12, 15, 17, 19, 21, 24 })
    {
        if (f > maxFret) break;
        const float cx = tab.fretless ? fretX (f, neck) : (fretX (f - 1, neck) + fretX (f, neck)) * 0.5f, cy = (yTop + yBot) * 0.5f, r = 6.0f;
        if (f % 12 == 0) { g.fillEllipse (cx - r, cy - 22 - r, 2 * r, 2 * r); g.fillEllipse (cx - r, cy + 22 - r, 2 * r, 2 * r); }
        else g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
    }
    // trastes
    for (int f = 0; f <= maxFret; ++f)
    {
        const float x = fretX (f, neck);
        if (tab.fretless && f > 0)
        {
            // sem traste: so uma linha fina de referencia onde o dedo para (como as fitinhas no violino)
            g.setColour (juce::Colour (0xffe8e0d0).withAlpha (0.3f));
            const float dash[] = { 4.0f, 4.0f };
            g.drawDashedLine (juce::Line<float> (x, yTop, x, yBot), dash, 2, 1.0f);
        }
        else
        {
            g.setColour (f == 0 ? juce::Colour (0xfff2ead8) : juce::Colour (0xffb8b8c0));
            g.fillRect (x - (f == 0 ? 3.0f : 1.0f), yTop, f == 0 ? 6.0f : 2.0f, yBot - yTop);
        }
        if (f > 0)
        {
            g.setColour (kText.withAlpha (f == 12 || f == 5 || f == 7 || f == 3 || f == 9 ? 0.75f : 0.35f));
            g.setFont (juce::FontOptions (11.0f));
            const float lw = fretX (f, neck) - fretX (f - 1, neck);
            g.drawText (juce::String (f), juce::Rectangle<float> (tab.fretless ? x - lw / 2 : fretX (f - 1, neck), yBot + 2, lw, 14),
                        juce::Justification::centred);
        }
    }
    // cordas
    for (int s = 0; s < nStr; ++s)
    {
        const float y = stringY (s, neck);
        const float th = juce::jmap ((float) s, 0.0f, (float) juce::jmax (1, nStr - 1), 3.6f, 1.6f);
        g.setColour (juce::Colour (0xffd9d4c7).withAlpha (0.85f));
        g.fillRect (neck.getX() + 20, y - th / 2, x1 - neck.getX() - 20, th);
        g.setColour (kText.withAlpha (0.8f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (nomeCorda (s), juce::Rectangle<float> (neck.getX(), y - 9, 18, 18), juce::Justification::centred);
    }
    auto noteCentre = [&] (const TabNote& n)
    {
        const float x = n.casa == 0 ? x0 - 20 : tab.fretless ? fretX (n.casa, neck) : (fretX (n.casa - 1, neck) + fretX (n.casa, neck)) * 0.5f;
        return juce::Point<float> (x, stringY (n.corda, neck));
    };
    // proximas notas: aneis numerados, cada vez mais fracos
    if (nxt >= 0)
        for (int k = 2; k >= 0; --k)
        {
            const int i = nxt + k;
            if (i >= (int) tab.notas.size()) continue;
            const auto& n = tab.notas[(size_t) i];
            if (n.t - now > 2.5) continue;
            const auto c = noteCentre (n);
            const float a = 0.75f - 0.2f * k, r = 11.0f;
            g.setColour (col.withAlpha (a * 0.25f));
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour (col.withAlpha (a));
            g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 2.0f);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (k + 1), juce::Rectangle<float> (c.x - r, c.y - r, 2 * r, 2 * r), juce::Justification::centred);
        }
    // nota atual: bolinha acesa com brilho
    if (cur >= 0)
    {
        const auto& n = tab.notas[(size_t) cur];
        const auto c = noteCentre (n);
        for (int k = 3; k >= 1; --k)
        {
            const float r = 14.0f + k * 5.0f;
            g.setColour (col.withAlpha (0.12f));
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        }
        const float r = 14.0f;
        g.setColour (col);
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (juce::String (n.casa), juce::Rectangle<float> (c.x - r, c.y - r, 2 * r, 2 * r), juce::Justification::centred);
    }

    // ---- tablatura rolando ----
    auto ta = tabArea.toFloat();
    g.setColour (juce::Colour (0xff100e1c));
    g.fillRoundedRectangle (ta, 6.0f);
    const float pad = 12.0f, step = (ta.getHeight() - 2 * pad) / juce::jmax (1, nStr - 1);
    auto tabY = [&] (int s) { return ta.getBottom() - pad - s * step; };
    for (int s = 0; s < nStr; ++s)
    {
        g.setColour (kText.withAlpha (0.22f));
        g.drawHorizontalLine ((int) tabY (s), ta.getX() + 22, ta.getRight() - 6);
        g.setColour (kText.withAlpha (0.6f));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (nomeCorda (s), juce::Rectangle<float> (ta.getX() + 4, tabY (s) - 8, 16, 16), juce::Justification::centred);
    }
    const double pxPerSec = 170.0;
    const float headX = ta.getX() + ta.getWidth() * 0.22f;
    const double tA = now - (headX - ta.getX()) / pxPerSec, tB = now + (ta.getRight() - headX) / pxPerSec;
    g.saveState();
    g.reduceClipRegion (ta.withTrimmedLeft (22).toNearestInt());
    auto first = std::lower_bound (tab.notas.begin(), tab.notas.end(), tA - 1.0, [] (const TabNote& n, double t) { return n.t < t; });
    for (auto it = first; it != tab.notas.end() && it->t < tB; ++it)
    {
        const float x = headX + (float) ((it->t - now) * pxPerSec), y = tabY (it->corda);
        const bool isCur = (int) std::distance (tab.notas.begin(), it) == cur;
        const juce::String s (it->casa);
        const float w = s.length() > 1 ? 22.0f : 16.0f;
        // duracao: tracinho atras do numero
        g.setColour (col.withAlpha (isCur ? 0.6f : 0.25f));
        g.fillRect (x, y - 1.5f, juce::jmax (0.0f, (float) ((it->fim - it->t) * pxPerSec) - 2), 3.0f);
        g.setColour (isCur ? col : juce::Colour (0xff100e1c));
        g.fillRoundedRectangle (x - w / 2, y - 8, w, 16, 4.0f);
        g.setColour (isCur ? juce::Colours::black : (it->t < now ? kText.withAlpha (0.35f) : kText));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (s, juce::Rectangle<float> (x - w / 2, y - 8, w, 16), juce::Justification::centred);
    }
    g.restoreState();
    g.setColour (col);
    g.fillRect (headX - 1, ta.getY() + 3, 2.0f, ta.getHeight() - 6);
}
