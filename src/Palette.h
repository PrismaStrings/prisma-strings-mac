#pragma once
#include <juce_graphics/juce_graphics.h>

// Cores do logo do Prisma Strings: cada instrumento tem a sua.
namespace palette
{
inline juce::Colour forInstrument (const juce::String& n)
{
    const auto s = n.toLowerCase();
    if (s.contains ("voz"))      return juce::Colour (0xffff3d7f);   // rosa (microfone)
    if (s.contains ("guitarra")) return juce::Colour (0xffffa31a);   // laranja/amarelo
    if (s.contains ("baixo"))    return juce::Colour (0xff39e05a);   // verde
    if (s.contains ("bateria"))  return juce::Colour (0xff3da5ff);   // azul
    if (s.contains ("piano") || s.contains ("teclado")) return juce::Colour (0xffb45cff);   // roxo
    return juce::Colour (0xff22d3c5);                                 // ciano
}
inline juce::Colour rainbow (int i)
{
    static const juce::uint32 c[] = { 0xffff3d7f, 0xffffa31a, 0xffffe14d, 0xff39e05a, 0xff3da5ff, 0xffb45cff };
    return juce::Colour (c[((i % 6) + 6) % 6]);
}
inline juce::ColourGradient titleGradient (float x0, float x1, float y)
{
    juce::ColourGradient g (rainbow (0), x0, y, rainbow (5), x1, y, false);
    for (int i = 1; i < 5; ++i) g.addColour (i / 5.0, rainbow (i));
    return g;
}
// degrade do nome no logo: roxo -> azul -> verde -> amarelo -> vermelho -> azul
inline juce::ColourGradient logoGradient (float x0, float x1, float y)
{
    juce::ColourGradient g (juce::Colour (0xffb45cff), x0, y, juce::Colour (0xff3da5ff), x1, y, false);
    g.addColour (0.2, juce::Colour (0xff3d6bff));
    g.addColour (0.4, juce::Colour (0xff39e05a));
    g.addColour (0.6, juce::Colour (0xffffe14d));
    g.addColour (0.8, juce::Colour (0xffff3b3b));
    return g;
}
}
