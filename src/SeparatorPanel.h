#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// "Baixar / Separar" dentro do proprio Prisma: um cartao no meio da janela (como uma tela de configuracao).
// Quem faz o trabalho pesado e o Separador de Musicas (Python, separador_cli.py), rodando escondido.
class SeparatorPanel : public juce::Component
{
public:
    SeparatorPanel();
    ~SeparatorPanel() override;

    void show();                                                  // aparece no meio da janela
    std::function<void (const juce::File&)> onOpenInPrisma;       // resultado pronto para abrir aqui
    bool isWorking() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Worker;
    std::unique_ptr<Worker> worker;

    static juce::File toolsDir();
    static juce::File python();
    static juce::File script();
    static juce::File outputBase();
    static juce::String shortName (const juce::File& src);
    static bool alreadySeparated (const juce::File& src);

    void choose();
    void download (bool soMusica = false);
    void separate (const juce::String& acao);
    void run (const juce::StringArray& args, const juce::String& kind);
    void handleLine (const juce::String& line);
    void finished (bool ok);
    void setBusy (bool b);
    void setFile (const juce::File& f);
    void closePanel();
    bool toPrisma() const { return tglPrisma.getToggleState(); }
    void updateTexts();

    juce::Rectangle<int> card, rowFile, rowUrl, rowOpts, rowDest, barArea;
    juce::File arquivo, resultado;
    juce::String jobKind, jobAcao;
    double progress = -1.0;
    bool gotError = false;

    juce::Label lblArq, lblUrl, lblTom, lblCont, lblDest, lblStatus;
    juce::TextEditor edtUrl;
    juce::ComboBox cmbTom;
    juce::Slider sldCont;
    juce::ToggleButton tglMetro { TRANS ("Metronomo") }, tglPrisma { TRANS ("Aqui no Prisma") }, tglReaper { "Reaper" };
    juce::TextButton btnEscolher { TRANS ("Escolher musica...") }, btnBaixar { TRANS ("Baixar") }, btnSoBaixar { TRANS ("So baixar (MP3)") },
        btnTudo, btnBaixo { TRANS ("Tirar so o BAIXO") }, btnBateria { TRANS ("Tirar so a BATERIA") },
        btnGuitarra { TRANS ("Tirar so a GUITARRA") }, btnVoz { TRANS ("Tirar so a VOZ") },
        btnAbrir { TRANS ("Abrir resultado") }, btnPasta { TRANS ("Abrir pasta") }, btnFechar { "X" };
    std::unique_ptr<juce::FileChooser> chooser;
};
