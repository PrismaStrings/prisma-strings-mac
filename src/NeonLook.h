#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Visual "Prisma": botoes com cores vivas (RGB forte), degrade e brilho na borda.
class NeonLook : public juce::LookAndFeel_V4
{
public:
    NeonLook()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0d0b16));
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1b1830));
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3da5ff));
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1830));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffff2bd6));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff3a3560));
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff15121f));
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1b1830));
        setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xffff2bd6));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        auto base = bg;
        if (! b.isEnabled()) base = base.withMultipliedSaturation (0.3f).withMultipliedBrightness (0.5f);
        if (down) base = base.darker (0.25f);
        else if (over) base = base.brighter (0.15f);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.30f), 0, r.getY(), base.darker (0.20f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 7.0f);
        // brilho na borda (a cor "de destaque" do botao)
        const auto glow = b.findColour (juce::TextButton::textColourOffId).isTransparent() ? base : b.getProperties()["glow"].isVoid() ? base.brighter (0.5f)
                         : juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["glow"]);
        g.setColour (glow.withAlpha (b.isEnabled() ? (over ? 1.0f : 0.8f) : 0.25f));
        g.drawRoundedRectangle (r, 7.0f, over ? 2.5f : 1.6f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override
    {
        return juce::FontOptions (juce::jmin (15.0f, h * 0.55f), juce::Font::bold);
    }
};
