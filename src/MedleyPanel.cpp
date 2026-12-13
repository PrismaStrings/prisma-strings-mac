#include "MedleyPanel.h"
#include "Paths.h"
#include "Palette.h"
#include "I18n.h"

static const juce::Colour kCard (0xff18152a), kRow (0xff231e3a), kText (0xffffffff), kSoft (0xffb9b4d0);

static juce::String tempo (double s)
{
    return juce::String ((int) (s / 60)) + ":" + juce::String (std::fmod (s, 60.0), 1).paddedLeft ('0', 4);
}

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

// ---------------- uma linha da lista: numero, musica, trecho, subir/descer/tirar ----------------
struct MedleyPanel::Row : public juce::Component
{
    Row (MedleyPanel& p, int idx) : owner (p), i (idx)
    {
        for (auto* b : { &up, &down, &del }) { addAndMakeVisible (b); colorir (*b, 0xff3a3358); }
        colorir (del, 0xffff1744);
        up.setTooltip (TRANS ("Subir (tocar antes)"));
        down.setTooltip (TRANS ("Descer (tocar depois)"));
        del.setTooltip (TRANS ("Tirar da lista"));
        up.onClick = [this] { owner.moveItem (i, -1); };
        down.onClick = [this] { owner.moveItem (i, +1); };
        del.onClick = [this] { owner.removeItem (i); };
    }
    void paint (juce::Graphics& g) override
    {
        const auto& it = owner.items[(size_t) i];
        auto r = getLocalBounds().reduced (2, 2);
        g.setColour (kRow);
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        const auto col = palette::rainbow (i);
        g.setColour (col);
        g.fillRoundedRectangle (r.removeFromLeft (6).toFloat(), 3.0f);
        r.removeFromLeft (8);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText (juce::String (i + 1), r.removeFromLeft (24), juce::Justification::centredLeft);
        r.setRight (up.getX() - 6);
        g.setColour (kText);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (it.titulo, r.removeFromTop (r.getHeight() / 2 + 2), juce::Justification::bottomLeft, true);
        g.setColour (kSoft);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (tr ("de %1 ate %2", tempo (it.inicio), tempo (it.fim)) + "   (" + juce::String (juce::roundToInt (it.fim - it.inicio)) + " s)",
                    r, juce::Justification::topLeft, true);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 10);
        del.setBounds (r.removeFromRight (30)); r.removeFromRight (4);
        down.setBounds (r.removeFromRight (30)); r.removeFromRight (4);
        up.setBounds (r.removeFromRight (30));
    }
    MedleyPanel& owner;
    int i;
    juce::TextButton up { juce::String::fromUTF8 ("\xe2\x96\xb2") }, down { juce::String::fromUTF8 ("\xe2\x96\xbc") }, del { "X" };
};

// ---------------- trabalho em segundo plano (Python) ----------------
struct MedleyPanel::Worker : public juce::Thread
{
    Worker (MedleyPanel& p, juce::StringArray a) : juce::Thread ("medley"), owner (&p), args (std::move (a)) {}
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
                post ([line] (MedleyPanel& s) { s.handleLine (line); });
            }
        }
        if (ok) ok = proc.waitForProcessToFinish (5000) && proc.getExitCode() == 0;
        post ([ok] (MedleyPanel& s) { s.finished (ok); });
    }
    void post (std::function<void (MedleyPanel&)> f)
    {
        auto sp = owner;
        juce::MessageManager::callAsync ([sp, f] { if (sp != nullptr) f (*sp); });
    }
    juce::Component::SafePointer<MedleyPanel> owner;
    juce::StringArray args;
    juce::ChildProcess proc;
};

// ---------------- painel ----------------
MedleyPanel::MedleyPanel()
{
    setWantsKeyboardFocus (true);
    for (auto* l : { &lblNome, &lblStatus, &lblVazio }) { addAndMakeVisible (l); l->setColour (juce::Label::textColourId, kText); l->setFont (juce::FontOptions (14.0f)); }
    lblNome.setText (TRANS ("Nome do medley:"), juce::dontSendNotification);
    lblStatus.setColour (juce::Label::textColourId, kSoft);
    lblVazio.setColour (juce::Label::textColourId, kSoft);
    lblVazio.setJustificationType (juce::Justification::centred);
    lblVazio.setText (TRANS ("A lista esta vazia. Escolha os trechos como explicado acima."), juce::dontSendNotification);
    lblVazio.setInterceptsMouseClicks (false, false);

    addAndMakeVisible (edtNome);
    edtNome.setText (TRANS ("Meu medley"), juce::dontSendNotification);
    edtNome.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff120f20));
    edtNome.setColour (juce::TextEditor::textColourId, kText);
    edtNome.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff3a3358));
    edtNome.setFont (juce::FontOptions (14.0f));
    edtNome.onTextChange = [this] { save(); };

    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&listContent, false);
    viewport.setScrollBarsShown (true, false);

    for (auto* t : { &tglCompassos, &tglIgualar })
    {
        addAndMakeVisible (t);
        t->setToggleState (true, juce::dontSendNotification);
        t->setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff00e676));
        t->setColour (juce::ToggleButton::textColourId, kText);
        t->onClick = [this] { save(); };
    }
    tglCompassos.setTooltip (TRANS ("Cada trecho comeca numa batida e tem compassos inteiros: a emenda cai no tempo certo."));
    tglIgualar.setTooltip (TRANS ("Musicas gravadas mais altas ou mais baixas ficam com o mesmo volume."));

    for (auto* b : { &btnMontar, &btnLimpar, &btnFechar }) addAndMakeVisible (b);
    colorir (btnMontar, 0xffd500f9);
    colorir (btnLimpar, 0xff3a3358);
    colorir (btnFechar, 0xff3a3358);
    btnMontar.onClick = [this] { build(); };
    btnLimpar.onClick = [this] { items.clear(); rebuildRows(); save(); };
    btnFechar.onClick = [this] { setVisible (false); };
    btnFechar.setTooltip (TRANS ("Fechar (Esc). Se estiver montando, continua por tras."));
    setBusy (false);
}

MedleyPanel::~MedleyPanel() { worker.reset(); }
bool MedleyPanel::isWorking() const { return worker != nullptr && worker->isThreadRunning(); }

void MedleyPanel::setStorage (juce::PropertiesFile* p)
{
    store = p;
    if (store == nullptr) return;
    auto v = juce::JSON::parse (store->getValue ("medley"));
    if (auto* arr = v["trechos"].getArray())
        for (auto& x : *arr)
            if (juce::File f (x["prisma"].toString()); f.existsAsFile())
                items.push_back ({ f, x["titulo"].toString(), (double) x["inicio"], (double) x["fim"] });
    if (v.hasProperty ("nome")) edtNome.setText (v["nome"].toString(), juce::dontSendNotification);
    if (v.hasProperty ("compassos")) tglCompassos.setToggleState ((bool) v["compassos"], juce::dontSendNotification);
    if (v.hasProperty ("igualar")) tglIgualar.setToggleState ((bool) v["igualar"], juce::dontSendNotification);
    rebuildRows();
}

void MedleyPanel::save()
{
    if (store == nullptr) return;
    auto* o = new juce::DynamicObject();
    o->setProperty ("nome", edtNome.getText());
    o->setProperty ("compassos", tglCompassos.getToggleState());
    o->setProperty ("igualar", tglIgualar.getToggleState());
    juce::Array<juce::var> arr;
    for (auto& it : items)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("prisma", it.prisma.getFullPathName());
        x->setProperty ("titulo", it.titulo);
        x->setProperty ("inicio", it.inicio);
        x->setProperty ("fim", it.fim);
        arr.add (juce::var (x));
    }
    o->setProperty ("trechos", arr);
    store->setValue ("medley", juce::JSON::toString (juce::var (o), true));
}

void MedleyPanel::addItem (const juce::File& prisma, const juce::String& titulo, double inicio, double fim)
{
    items.push_back ({ prisma, titulo, inicio, fim });
    rebuildRows();
    save();
}

void MedleyPanel::moveItem (int i, int delta)
{
    const int j = i + delta;
    if (j < 0 || j >= (int) items.size() || isWorking()) return;
    std::swap (items[(size_t) i], items[(size_t) j]);
    save();
    // a linha clicada vai ser recriada: refaz a lista so depois que o clique terminar
    juce::Component::SafePointer<MedleyPanel> sp (this);
    juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->rebuildRows(); });
}

void MedleyPanel::removeItem (int i)
{
    if (i < 0 || i >= (int) items.size() || isWorking()) return;
    items.erase (items.begin() + i);
    save();
    juce::Component::SafePointer<MedleyPanel> sp (this);
    juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->rebuildRows(); });
}

void MedleyPanel::rebuildRows()
{
    rows.clear();
    for (int i = 0; i < (int) items.size(); ++i)
        listContent.addAndMakeVisible (rows.add (new Row (*this, i)));
    lblVazio.setVisible (items.empty());
    resized();
    setBusy (isWorking());
    if (onListChanged) onListChanged();
}

void MedleyPanel::setBusy (bool b)
{
    btnMontar.setEnabled (! b && ! items.empty());
    btnLimpar.setEnabled (! b && ! items.empty());
    edtNome.setEnabled (! b);
    tglCompassos.setEnabled (! b);
    tglIgualar.setEnabled (! b);
    for (auto* r : rows) r->setEnabled (! b);
    btnMontar.setButtonText (items.empty() ? juce::String (TRANS ("Montar o medley"))
                                           : tr ("Montar o medley  (%1 trechos)", juce::String ((int) items.size())));
    repaint();
}

void MedleyPanel::show()
{
    if (! isWorking() && lblStatus.getText().isEmpty())
        lblStatus.setText (items.empty() ? juce::String() : TRANS ("Confira a ordem e clique em Montar o medley."), juce::dontSendNotification);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void MedleyPanel::build()
{
    if (isWorking() || items.empty()) return;
    const auto py = paths::pythonExe(), script = paths::toolsDir().getChildFile ("medley_cli.py");
    if (! py.existsAsFile() || ! script.existsAsFile())
    {
        lblStatus.setText (TRANS ("Para montar o medley e preciso ter o Separador de Musicas instalado."), juce::dontSendNotification);
        return;
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("nome", edtNome.getText().trim().isEmpty() ? juce::String (TRANS ("Meu medley")) : edtNome.getText().trim());
    o->setProperty ("compassos", tglCompassos.getToggleState());
    o->setProperty ("igualar", tglIgualar.getToggleState());
    juce::Array<juce::var> arr;
    for (auto& it : items)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("prisma", it.prisma.getFullPathName());
        x->setProperty ("inicio", it.inicio);
        x->setProperty ("fim", it.fim);
        arr.add (juce::var (x));
    }
    o->setProperty ("trechos", arr);
    const auto req = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("prisma_medley.json");
    req.replaceWithText (juce::JSON::toString (juce::var (o)));

    gotError = false;
    resultado = juce::File();
    progress = 0.0;
    lblStatus.setColour (juce::Label::textColourId, kText);
    lblStatus.setText (TRANS ("Comecando..."), juce::dontSendNotification);
    worker = std::make_unique<Worker> (*this, juce::StringArray { py.getFullPathName(), script.getFullPathName(), req.getFullPathName() });
    worker->startThread();
    setBusy (true);
}

void MedleyPanel::handleLine (const juce::String& line)
{
    const auto tipo = line.upToFirstOccurrenceOf (" ", false, false);
    const auto v = line.fromFirstOccurrenceOf (" ", false, false);
    if (tipo == "MSG") lblStatus.setText (i18n::fromPython (v), juce::dontSendNotification);
    else if (tipo == "PROG") { progress = v.getIntValue() / 100.0; repaint (barArea); }
    else if (tipo == "FIM") resultado = juce::File (v);
    else if (tipo == "ERRO")
    {
        gotError = true;
        lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xffff5252));
        lblStatus.setText (TRANS ("Deu erro: ") + v.upToFirstOccurrenceOf ("||", false, false).trim(), juce::dontSendNotification);
        lblStatus.setTooltip (v);
    }
}

void MedleyPanel::finished (bool ok)
{
    worker.reset();
    setBusy (false);
    if (! ok || ! resultado.existsAsFile())
    {
        progress = -1.0;
        if (! gotError)
        {
            lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xffff5252));
            lblStatus.setText (TRANS ("Nao consegui montar o medley."), juce::dontSendNotification);
        }
        return;
    }
    progress = 1.0;
    lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xff00e676));
    if (onOpenInPrisma) { onOpenInPrisma (resultado); setVisible (false); }
}

void MedleyPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! card.contains (e.getPosition())) setVisible (false);
}

bool MedleyPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { setVisible (false); return true; }
    return true;
}

void MedleyPanel::paint (juce::Graphics& g)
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
    g.setColour (kCard);
    g.fillRoundedRectangle (c, 14.0f);
    g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), c.getY()));
    g.drawRoundedRectangle (c.reduced (1.0f), 14.0f, 2.0f);

    auto t = card.reduced (24, 0).withTrimmedTop (18).withHeight (40);
    g.setGradientFill (palette::titleGradient ((float) t.getX() + 180, (float) t.getRight() - 180, 0));
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("Medley", t, juce::Justification::centred);
    g.setColour (kSoft);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (TRANS ("Junte trechos de varias musicas numa so, cada um no seu tempo"), t.translated (0, 38).withHeight (20), juce::Justification::centred);

    // como usar
    g.setColour (kRow);
    g.fillRoundedRectangle (helpBox.toFloat(), 8.0f);
    auto h = helpBox.reduced (14, 8);
    const juce::String passos[] = { TRANS ("1.  Abra uma musica ja separada (Baixar / Separar ou Abrir musica)."),
                                    TRANS ("2.  Arraste na onda para escolher o trecho."),
                                    TRANS ("3.  Botao direito na onda  >  Adicionar este trecho ao medley.  Repita com as outras.") };
    g.setFont (juce::FontOptions (13.5f));
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (palette::rainbow (i + 2));
        g.drawText (passos[i], h.removeFromTop (h.getHeight() / (3 - i)), juce::Justification::centredLeft, true);
    }

    g.setColour (juce::Colour (0xff120f20));
    g.fillRoundedRectangle (listBox.toFloat(), 8.0f);

    auto b = barArea.toFloat();
    g.setColour (juce::Colour (0xff120f20));
    g.fillRoundedRectangle (b, 5.0f);
    if (progress > 0.0)
    {
        g.setGradientFill (palette::titleGradient (b.getX(), b.getRight(), b.getY()));
        g.fillRoundedRectangle (b.withWidth ((float) (b.getWidth() * juce::jlimit (0.0, 1.0, progress))), 5.0f);
    }
}

void MedleyPanel::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (juce::jmin (720, getWidth() - 40), juce::jmin (660, getHeight() - 30));
    btnFechar.setBounds (card.getRight() - 44, card.getY() + 12, 32, 28);
    auto r = card.reduced (24, 0);
    r.removeFromTop (88);
    helpBox = r.removeFromTop (78);
    r.removeFromTop (12);
    {
        auto x = r.removeFromTop (30);
        lblNome.setBounds (x.removeFromLeft (130));
        edtNome.setBounds (x.removeFromLeft (300).reduced (0, 2));
    }
    r.removeFromTop (10);
    auto bottom = r.removeFromBottom (18);   // margem
    auto acoes = r.removeFromBottom (48);
    r.removeFromBottom (6);
    lblStatus.setBounds (r.removeFromBottom (24));
    barArea = r.removeFromBottom (10);
    r.removeFromBottom (12);
    {
        auto x = r.removeFromBottom (28);
        tglCompassos.setBounds (x.removeFromLeft (330));
        tglIgualar.setBounds (x);
    }
    r.removeFromBottom (8);
    listBox = r;
    viewport.setBounds (listBox.reduced (6));
    lblVazio.setBounds (listBox);
    const int rowH = 56;
    const int w = viewport.getWidth() - (items.size() * rowH > (size_t) viewport.getHeight() ? viewport.getScrollBarThickness() : 0);
    listContent.setSize (w, (int) items.size() * rowH);
    for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, i * rowH, w, rowH);
    btnLimpar.setBounds (acoes.removeFromLeft (170));
    acoes.removeFromLeft (10);
    btnMontar.setBounds (acoes);
    juce::ignoreUnused (bottom);
}
