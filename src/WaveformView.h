#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"

// Onda da musica (em cima) e da gravacao (embaixo), com zoom ate a amostra.
// Roda do mouse = zoom no ponto do mouse | Shift+roda ou arrastar com o botao do meio = rolar
// Clique = marcacao | Arrastar a bandeirinha ou na regua = mover a marcacao | Arrastar na onda = selecionar trecho
// Com a musica tocando, mexer na marcacao NAO pula a musica (so muda para onde ela volta ao parar)
class WaveformView : public juce::Component, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    explicit WaveformView (AudioEngine& e);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    bool hasSelection() const { return selB > selA; }
    juce::int64 selStart() const { return selA; }
    juce::int64 selEnd() const { return selB; }
    void clearSelection() { selA = selB = 0; repaint(); }
    void setSelection (juce::int64 a, juce::int64 b) { selA = a; selB = b; repaint(); }
    void zoomToFit();
    juce::String takeInstrument { "Baixo" };   // cor da minha gravacao
    void zoomBy (double factor, float anchorX);
    // setas do teclado: rolar (fracao da tela; negativo = para a esquerda) e zoom no meio da tela
    void scrollByScreens (double f);
    void zoomCentre (double factor) { zoomBy (factor, getWidth() * 0.5f); }
    std::function<void (double inicioSec, double fimSec)> onAddToMedley;   // botao direito > Adicionar ao medley

private:
    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void updateScrollBar();
    juce::ScrollBar hbar { false };          // barra de rolagem horizontal, como a do Reaper
    static constexpr int kBarH = 14;
    void rebuildPeaks();
    void syncPeaks();
    juce::int64 xToSample (float x) const { return (juce::int64) (viewStart + x * spp); }
    float sampleToX (double s) const { return (float) ((s - viewStart) / spp); }
    void drawLane (juce::Graphics&, juce::Rectangle<int>, const std::function<float (juce::int64)>& sampleAt, juce::int64 len,
                   const std::vector<float>& pkMin, const std::vector<float>& pkMax, juce::Colour);
    void drawRuler (juce::Graphics&, juce::Rectangle<int>);

    AudioEngine& eng;
    double viewStart = 0, spp = 1000;   // amostras por pixel
    juce::int64 selA = 0, selB = 0, dragAnchor = 0;
    bool followPaused = false, wasPlayingFollow = false;
    bool dragging = false, panning = false, fitMode = true;
    float panLastX = 0;
    // marcacao estilo Reaper: arrasta pela bandeirinha/linha ou pela regua; passar o mouse mostra o tempo
    float hoverX = -1.0f;
    bool movingMarker = false;
    float markerX() const { return sampleToX (eng.cursorSec * eng.getSampleRate()); }
    bool overMarker (const juce::MouseEvent& e) const { return std::abs ((float) e.x - markerX()) <= 6.0f || e.y < 40; }
    void setMarkerAt (float x);
    void showMenu (const juce::MouseEvent& e);
    int seenTake = -1, seenBacking = -1;
    static constexpr int PK = 256;
    std::vector<float> bMin, bMax, tMin, tMax, bMono;
    std::vector<std::vector<float>> sMin, sMax;   // picos de cada instrumento
    int seenStemsV = -1;
};
