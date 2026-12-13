#pragma once
#include <juce_core/juce_core.h>

// Onde ficam o Separador (scripts Python) e o Python.
// Instalado (presente para os amigos): tudo dentro de "<pasta do Prisma>/separador", com um Python proprio em "python/".
// No PC de desenvolvimento: ~/separador-baixo com o venv.
namespace paths
{
// Pasta dos arquivos que vem junto do programa. Windows: ao lado do .exe. Mac: dentro do pacote (.app/Contents/Resources).
inline juce::File resourcesDir()
{
    const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
   #if JUCE_MAC
    return exeDir.getSiblingFile ("Resources");
   #else
    return exeDir;
   #endif
}
inline juce::File bundledTools()
{
    return resourcesDir().getChildFile ("separador");
}
inline juce::File toolsDir()
{
    const auto b = bundledTools();
    if (b.getChildFile ("separador_cli.py").existsAsFile()) return b;
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("separador-baixo");
}
// Timbres de fabrica (amps NAM e caixas IR de licenca livre) que vem junto com o instalador
inline juce::File bundledTones()
{
    return resourcesDir().getChildFile ("timbres");
}
inline juce::File pythonExe()
{
   #if JUCE_MAC
    const auto b = bundledTools().getChildFile ("python/bin/python3");
   #else
    const auto b = bundledTools().getChildFile ("python/python.exe");
   #endif
    if (b.existsAsFile()) return b;
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("separador-baixo/venv/Scripts/python.exe");
}
}
