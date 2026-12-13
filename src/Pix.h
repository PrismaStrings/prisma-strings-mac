#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "Palette.h"
#include "I18n.h"

// Doacao por Pix e links do Prisma. Vazio em kKey = nao mostra nada de doacao.
namespace pix
{
    inline constexpr const char* kKey = "sos@prismastrings.com";
    // "Pix copia e cola" (BR Code estatico, sem valor). Gerado com o QR de docs/pix_qr.png - se trocar a chave, gerar os dois de novo.
    inline constexpr const char* kPayload = "00020126430014br.gov.bcb.pix0121sos@prismastrings.com5204000053039865802BR5914PRISMA STRINGS6006BRASIL62070503***63049D2C";
    inline constexpr const char* kLinks = "https://prismastrings.com/links";   // pagina com site, YouTube, Instagram, TikTok...

    inline bool enabled() { return juce::String (kKey).isNotEmpty(); }

    inline juce::Image qr()
    {
        static juce::Image img = juce::ImageCache::getFromMemory (BinaryData::pix_qr_png, BinaryData::pix_qr_pngSize);
        return img;
    }

    // QR com borda branca arredondada (o QR ja tem a margem branca dentro da imagem)
    inline void drawQr (juce::Graphics& g, juce::Rectangle<float> r)
    {
        auto img = qr();
        if (! img.isValid()) return;
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (r, 10.0f);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);   // pixels nitidos
        g.drawImage (img, r.reduced (4.0f), juce::RectanglePlacement::centred);
    }
}

// Janela "Apoie o Prisma": QR do Pix, chave para copiar e o link das redes.
class DonateView : public juce::Component
{
public:
    DonateView()
    {
        for (auto* b : { &btnClose, &btnKey, &btnPaste, &btnLinks }) addAndMakeVisible (b);
        btnClose.onClick = [this] { setVisible (false); };
        btnClose.setTooltip (TRANS ("Fechar"));
        btnKey.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (pix::kKey);
            btnKey.setButtonText (TRANS ("Chave copiada! Obrigado :)"));
        };
        btnPaste.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (pix::kPayload);
            btnPaste.setButtonText (TRANS ("Copiado! Cole no app do banco"));
        };
        btnPaste.setTooltip (TRANS ("No app do banco: Pix > Pix copia e cola"));
        btnLinks.onClick = [] { juce::URL (pix::kLinks).launchInDefaultBrowser(); };
        btnLinks.setTooltip (pix::kLinks);
        auto cor = [] (juce::TextButton& b, juce::uint32 c)
        {
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (c));
            b.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        };
        cor (btnKey, 0xff00a868); cor (btnPaste, 0xff2b7bff); cor (btnLinks, 0xffc03cff); cor (btnClose, 0xff3a3550);
    }

    void visibilityChanged() override
    {
        if (isVisible())   // ao abrir de novo, volta os textos originais
        {
            btnKey.setButtonText (TRANS ("Copiar chave Pix"));
            btnPaste.setButtonText (TRANS ("Copiar Pix copia e cola"));
            btnLinks.setButtonText (TRANS ("Siga o Prisma: site e redes sociais"));
        }
    }

    void resized() override
    {
        auto c = card();
        btnClose.setBounds (c.getRight() - 46, c.getY() + 12, 30, 26);
        auto right = c.reduced (26).withTrimmedTop (64).withTrimmedLeft (250);
        right.removeFromTop (150);
        btnKey.setBounds (right.removeFromTop (36)); right.removeFromTop (8);
        btnPaste.setBounds (right.removeFromTop (36)); right.removeFromTop (8);
        btnLinks.setBounds (right.removeFromTop (36));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        auto c = card().toFloat();
        g.setColour (juce::Colour (0xf7141126));
        g.fillRoundedRectangle (c, 14.0f);
        g.setGradientFill (palette::logoGradient (c.getX(), c.getRight(), 0));
        g.drawRoundedRectangle (c, 14.0f, 2.0f);

        auto in = c.reduced (26.0f);
        g.setGradientFill (palette::logoGradient (in.getX(), in.getX() + 360, 0));
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText (TRANS ("Apoie o Prisma Strings"), in.removeFromTop (34), juce::Justification::topLeft);
        in.removeFromTop (30);

        pix::drawQr (g, in.removeFromLeft (226).removeFromTop (226));
        in.removeFromLeft (24);
        g.setColour (juce::Colours::white.withAlpha (0.88f));
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (TRANS ("O Prisma e gratis e vai continuar gratis. Se ele te ajudou e voce quiser, mande qualquer valor por Pix: aponte a camera do app do banco para o QR ou copie a chave. Nao e obrigatorio e nao libera nada a mais."),
                          in.removeFromTop (96).toNearestInt(), juce::Justification::topLeft, 5);
        g.setColour (juce::Colour (0xff39e05a));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (TRANS ("Chave Pix (e-mail):") + "  " + pix::kKey, in.removeFromTop (34), juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (TRANS ("O Pix chega no nome do criador do Prisma."), card().toFloat().reduced (26.0f).removeFromBottom (18),
                    juce::Justification::centredLeft);
    }

private:
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (760, getWidth() - 40), juce::jmin (420, getHeight() - 40)); }
    void mouseDown (const juce::MouseEvent& e) override { if (! card().contains (e.getPosition())) setVisible (false); }
    juce::TextButton btnClose { "X" }, btnKey, btnPaste, btnLinks;
};
