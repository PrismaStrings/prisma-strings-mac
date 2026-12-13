#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

// Medley (pot-pourri): lista de trechos de varias musicas separadas -> uma sessao nova, no tempo certo.
// Quem monta e o medley_cli.py (Python, junto do Separador), rodando escondido.
class MedleyPanel : public juce::Component
{
public:
    MedleyPanel();
    ~MedleyPanel() override;

    void setStorage (juce::PropertiesFile* p);                        // guarda a lista entre uma vez e outra
    void addItem (const juce::File& prisma, const juce::String& titulo, double inicio, double fim);
    int numItems() const { return (int) items.size(); }
    void show();
    std::function<void (const juce::File&)> onOpenInPrisma;
    std::function<void()> onListChanged;
    bool isWorking() const;
    void build();                                                     // Montar o medley

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Item { juce::File prisma; juce::String titulo; double inicio = 0, fim = 0; };
    struct Row;
    struct Worker;
    std::vector<Item> items;
    juce::OwnedArray<Row> rows;
    std::unique_ptr<Worker> worker;
    juce::PropertiesFile* store = nullptr;

    void rebuildRows();
    void save();
    void moveItem (int i, int delta);
    void removeItem (int i);
    void handleLine (const juce::String&);
    void finished (bool ok);
    void setBusy (bool);

    juce::Rectangle<int> card, helpBox, listBox, barArea;
    juce::Component listContent;
    juce::Viewport viewport;
    juce::Label lblNome, lblStatus, lblVazio;
    juce::TextEditor edtNome;
    juce::ToggleButton tglCompassos { TRANS ("Cortar em compassos inteiros (4 tempos)") }, tglIgualar { TRANS ("Igualar o volume das musicas") };
    juce::TextButton btnMontar { TRANS ("Montar o medley") }, btnLimpar { TRANS ("Limpar a lista") }, btnFechar { "X" };
    double progress = -1.0;
    bool gotError = false;
    juce::File resultado;
};
