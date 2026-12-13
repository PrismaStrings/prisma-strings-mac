#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"

// Tablatura gerada a partir da faixa separada (tools/tablatura.py -> json)
struct TabNote { double t = 0, fim = 0; int corda = 0, casa = 0, midi = 0; };
struct Tablature
{
    std::vector<int> cordas;          // MIDI de cada corda solta, da mais grave para a mais aguda
    std::vector<TabNote> notas;       // em ordem de tempo
    juce::String instrumento { "Baixo" };
    bool fretless = false;            // sem traste (violino, fretless...): desenha marcas em vez de trastes
    bool valid() const { return ! cordas.empty() && ! notas.empty(); }
    static Tablature load (const juce::File& json);
};

// Instrumentos que a tablatura sabe desenhar. Cordas soltas em MIDI, na ordem fisica
// (a de baixo na tablatura primeiro; normalmente da mais grave para a mais aguda).
struct TabInstrument
{
    const char* familia;   // 1a pergunta: qual instrumento
    const char* opcao;     // 2a pergunta: quantas cordas / afinacao
    const char* nome;      // aparece na tela
    const char* arquivo;   // parte do nome do arquivo salvo (ex.: "Musica - baixo 4 cordas.json")
    const char* faixa;     // qual faixa separada ele escuta
    const char* faixa2;    // se essa nao existir, tenta esta ("" = nenhuma)
    std::vector<int> cordas;
    int soSolta = -1;      // corda que so toca solta (5a corda curta do banjo)
    bool fretless = false;
    int maxCasa = 20;
    int programa = 33;     // som no arquivo .gp5 (General MIDI)
};
inline const std::vector<TabInstrument>& tabInstruments()
{
    static const std::vector<TabInstrument> v {
        { "Baixo", "4 cordas", "Baixo 4 cordas", "baixo 4 cordas", "baixo", "", { 28, 33, 38, 43 }, -1, false, 20, 33 },              // E A D G
        { "Baixo", "5 cordas", "Baixo 5 cordas", "baixo 5 cordas", "baixo", "", { 23, 28, 33, 38, 43 }, -1, false, 22, 33 },          // B E A D G
        { "Baixo", "6 cordas", "Baixo 6 cordas", "baixo 6 cordas", "baixo", "", { 23, 28, 33, 38, 43, 48 }, -1, false, 24, 33 },      // B E A D G C
        { "Baixo fretless (sem traste)", "4 cordas", "Baixo fretless 4 cordas", "baixo fretless 4 cordas", "baixo", "", { 28, 33, 38, 43 }, -1, true, 20, 35 },
        { "Baixo fretless (sem traste)", "5 cordas", "Baixo fretless 5 cordas", "baixo fretless 5 cordas", "baixo", "", { 23, 28, 33, 38, 43 }, -1, true, 20, 35 },
        { "Contrabaixo acustico", "4 cordas", "Contrabaixo acustico 4 cordas", "contrabaixo 4 cordas", "baixo", "outros", { 28, 33, 38, 43 }, -1, true, 17, 32 },
        { "Contrabaixo acustico", "5 cordas", "Contrabaixo acustico 5 cordas", "contrabaixo 5 cordas", "baixo", "outros", { 23, 28, 33, 38, 43 }, -1, true, 17, 32 },
        { "Guitarra", "6 cordas", "Guitarra 6 cordas", "guitarra 6 cordas", "guitarra", "outros", { 40, 45, 50, 55, 59, 64 }, -1, false, 22, 29 },          // E A D G B E
        { "Guitarra", "7 cordas", "Guitarra 7 cordas", "guitarra 7 cordas", "guitarra", "outros", { 35, 40, 45, 50, 55, 59, 64 }, -1, false, 24, 29 },      // B E A D G B E
        { "Guitarra", "8 cordas", "Guitarra 8 cordas", "guitarra 8 cordas", "guitarra", "outros", { 30, 35, 40, 45, 50, 55, 59, 64 }, -1, false, 24, 29 },  // F# B E A D G B E
        { "Violao", "6 cordas (aco ou nylon)", "Violao 6 cordas", "violao 6 cordas", "guitarra", "outros", { 40, 45, 50, 55, 59, 64 }, -1, false, 19, 24 },
        { "Violao", "7 cordas (7a em Do)", "Violao 7 cordas", "violao 7 cordas", "guitarra", "outros", { 36, 40, 45, 50, 55, 59, 64 }, -1, false, 19, 24 },
        { "Cavaquinho", "4 cordas (Re Sol Si Re)", "Cavaquinho", "cavaquinho", "guitarra", "outros", { 62, 67, 71, 74 }, -1, false, 17, 25 },
        { "Ukulele", "4 cordas (Sol Do Mi La)", "Ukulele", "ukulele", "guitarra", "outros", { 67, 60, 64, 69 }, -1, false, 15, 24 },
        { "Bandolim", "4 pares de cordas (Sol Re La Mi)", "Bandolim", "bandolim", "guitarra", "outros", { 55, 62, 69, 76 }, -1, false, 17, 25 },
        { "Banjo", "5 cordas (Sol aberto)", "Banjo 5 cordas", "banjo 5 cordas", "guitarra", "outros", { 67, 50, 55, 59, 62 }, 0, false, 22, 105 },
        { "Banjo", "4 cordas (tenor)", "Banjo 4 cordas", "banjo 4 cordas", "guitarra", "outros", { 48, 55, 62, 69 }, -1, false, 19, 105 },
        { "Viola caipira", "5 pares - cebolao em Mi", "Viola caipira (cebolao Mi)", "viola caipira cebolao mi", "guitarra", "outros", { 47, 52, 56, 59, 64 }, -1, false, 17, 25 },
        { "Viola caipira", "5 pares - cebolao em Re", "Viola caipira (cebolao Re)", "viola caipira cebolao re", "guitarra", "outros", { 45, 50, 54, 57, 62 }, -1, false, 17, 25 },
        { "Violino", "4 cordas (Sol Re La Mi)", "Violino", "violino", "outros", "guitarra", { 55, 62, 69, 76 }, -1, true, 20, 40 },
        { "Viola de arco", "4 cordas (Do Sol Re La)", "Viola de arco", "viola de arco", "outros", "guitarra", { 48, 55, 62, 69 }, -1, true, 19, 41 },
        { "Violoncelo", "4 cordas (Do Sol Re La)", "Violoncelo", "violoncelo", "outros", "baixo", { 36, 43, 50, 57 }, -1, true, 19, 42 },
    };
    return v;
}
inline int findTabInstrument (const juce::String& arquivo)
{
    const auto& v = tabInstruments();
    for (int i = 0; i < (int) v.size(); ++i)
        if (arquivo == v[(size_t) i].arquivo) return i;
    return 0;
}

// Braco do instrumento + tablatura rolando, sincronizados com a musica (estilo "Guitar Pro").
class FretboardView : public juce::Component, private juce::Timer
{
public:
    explicit FretboardView (AudioEngine& e);
    void setTab (Tablature t);
    const Tablature& getTab() const { return tab; }
    void setMessage (const juce::String& m) { message = m; repaint(); }
    void setCanGenerate (bool can, const juce::String& why);
    std::function<void()> onGenerate;
    std::function<void()> onClose;            // X / botao direito > Fechar
    // instrumento escolhido (indice em tabInstruments())
    int getInstrument() const { return instr; }
    void setInstrument (int i) { instr = juce::jlimit (0, (int) tabInstruments().size() - 1, i); updateGenText(); }
    std::function<void (int)> onInstrumentChanged;
    // caixa de perguntas: qual instrumento? quantas cordas?
    void pickInstrument();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    int currentIndex (double now) const;       // nota soando agora (-1 = nenhuma)
    int nextIndex (double now) const;          // primeira nota que ainda vai comecar
    float fretX (int fret, juce::Rectangle<float> neck) const;
    float stringY (int corda, juce::Rectangle<float> neck) const;

    AudioEngine& eng;
    Tablature tab;
    int maxFret = 12;
    juce::String message;
    juce::TextButton btnGen { TRANS ("Gerar tablatura") };
    juce::TextButton btnInstr, btnClose { "X" };
    void showMenu();
    int instr = 0;
    void askStrings (const juce::String& familia);
    void updateGenText();
    juce::Rectangle<int> neckArea, tabArea;
    double lastNow = -1;
};
