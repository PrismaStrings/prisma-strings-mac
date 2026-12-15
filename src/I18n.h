#pragma once
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include "BinaryData.h"
#include <regex>

// Idiomas do Prisma. O texto original (no codigo) e o portugues; os outros vem de lang/<codigo>.txt,
// embutidos no exe, no formato de traducao do JUCE:  "texto original" = "traducao"
// Use TRANS("...") nos textos da tela e tr("... %1 ...", valor) quando houver partes que mudam.
namespace i18n
{
struct Lang { const char* code; const char* name; };
inline const Lang kLangs[] = {
    { "pt", "Portugu\xc3\xaas" },
    { "en", "English" },
    { "es", "Espa\xc3\xb1ol" },
    { "it", "Italiano" },
    { "fr", "Fran\xc3\xa7" "ais" },
    { "de", "Deutsch" },
    { "zh", "\xe4\xb8\xad\xe6\x96\x87 (\xe7\xae\x80\xe4\xbd\x93)" },
    { "ja", "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e" },
};

inline juce::String& current() { static juce::String c ("pt"); return c; }

inline bool isSupported (const juce::String& code)
{
    for (auto& l : kLangs) if (code == l.code) return true;
    return false;
}

inline juce::String nameOf (const juce::String& code)
{
    for (auto& l : kLangs) if (code == l.code) return juce::String::fromUTF8 (l.name);
    return code;
}

// mesmo arquivo de configuracao que o MainComponent usa
inline std::unique_ptr<juce::PropertiesFile> openSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "PrismaStrings";
    o.filenameSuffix = ".settings";
    o.folderName = "Prisma Strings";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

// escolhido no programa > escolhido no instalador (idioma.txt ao lado do exe) > idioma do Windows > portugues
inline juce::String chooseLanguage()
{
    if (auto s = openSettings(); s != nullptr)
        if (auto v = s->getValue ("idioma"); isSupported (v)) return v;
    const auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("idioma.txt");
    if (auto v = f.loadFileAsString().trim().toLowerCase().substring (0, 2); isSupported (v)) return v;
    if (auto v = juce::SystemStats::getUserLanguage().toLowerCase().substring (0, 2); isSupported (v)) return v;
    return "pt";
}

inline void saveLanguage (const juce::String& code)
{
    if (auto s = openSettings(); s != nullptr) { s->setValue ("idioma", code); s->saveIfNeeded(); }
}

inline void apply (const juce::String& code)
{
    current() = isSupported (code) ? code : juce::String ("pt");
    if (current() == "pt") { juce::LocalisedStrings::setCurrentMappings (nullptr); return; }
    int size = 0;
    const auto res = "lang_" + current() + "_txt";
    if (auto* data = BinaryData::getNamedResource (res.toRawUTF8(), size); data != nullptr && size > 0)
        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (juce::String::fromUTF8 (data, size), false));
    else
        juce::LocalisedStrings::setCurrentMappings (nullptr);
}

// traduz e troca %1, %2, %3 pelos valores
inline juce::String tr (const juce::String& s, const juce::String& a = {}, const juce::String& b = {}, const juce::String& c = {})
{
    return juce::translate (s).replace ("%1", a).replace ("%2", b).replace ("%3", c);
}

// nomes das notas: Do Re Mi nos idiomas latinos, C D E nos outros
inline bool usesSolfege() { const auto& c = current(); return c == "pt" || c == "es" || c == "it" || c == "fr"; }

inline juce::String noteName (int pc)
{
    static const char* sol[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    static const char* fr[]  = { "Do", "Do#", "R\xc3\xa9", "R\xc3\xa9#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    static const char* let[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    pc = ((pc % 12) + 12) % 12;
    if (current() == "fr") return juce::String::fromUTF8 (fr[pc]);
    return usesSolfege() ? sol[pc] : let[pc];
}

// tonica do tom (com bemois, como no portugues "Mi♭")
inline juce::String keyNote (int pc, const juce::String& portugues)
{
    if (current() == "pt") return portugues;
    static const char* sol[] = { "Do", "Do#", "Re", "Mi\xe2\x99\xad", "Mi", "Fa", "Fa#", "Sol", "La\xe2\x99\xad", "La", "Si\xe2\x99\xad", "Si" };
    static const char* fr[]  = { "Do", "Do#", "R\xc3\xa9", "Mi\xe2\x99\xad", "Mi", "Fa", "Fa#", "Sol", "La\xe2\x99\xad", "La", "Si\xe2\x99\xad", "Si" };
    static const char* let[] = { "C", "C#", "D", "E\xe2\x99\xad", "E", "F", "F#", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    pc = ((pc % 12) + 12) % 12;
    return juce::String::fromUTF8 (current() == "fr" ? fr[pc] : usesSolfege() ? sol[pc] : let[pc]);
}

// Mensagens que vem do Separador (Python, sempre em portugues). Frases fixas sao traduzidas direto;
// as que tem partes que mudam seguem um modelo com %1, %2...
inline juce::String fromPython (const juce::String& line)
{
    if (current() == "pt") return line;
    if (auto t = juce::translate (line); t != line) return t;
    static const char* models[] = {
        "Baixando: %1",
        "O YouTube recusou, tentando de outro jeito (%1)...",
        "Baixado (%1, %2 kbps)",
        "Separando %1 min de audio... (cerca de 1 minuto)",
        "Mudando o tom (%1): %2 (%3)...",
        "Pronto! Abrindo aqui no Prisma...%1",
        "Pronto! Projeto do Reaper criado.%1",
        "Trecho %1: %2  (%3",
        "Montando: %1 (%2)...",
        "Pronto! %1 trechos, %2 de musica.",
        "Pronto! %1",
    };
    for (auto* m : models)
    {
        // monta uma expressao regular: partes fixas escapadas, %N vira (.*)
        juce::String model (m), rx;
        for (int i = 0; i < model.length(); ++i)
        {
            if (model[i] == '%' && i + 1 < model.length() && juce::CharacterFunctions::isDigit (model[i + 1])) { rx << "(.*)"; ++i; continue; }
            const juce::juce_wchar ch = model[i];
            if (juce::String ("\\^$.|?*+()[]{}").containsChar (ch)) rx << "\\";
            rx << juce::String::charToString (ch);
        }
        std::smatch mm;
        const std::string text = line.toStdString();
        if (std::regex_match (text, mm, std::regex (rx.toStdString())))
        {
            juce::StringArray parts;
            for (size_t k = 1; k < mm.size(); ++k) parts.add (juce::translate (juce::String::fromUTF8 (mm[k].str().c_str())));   // "Baixo", "-1 tom"... tambem
            return tr (model, parts[0], parts[1], parts[2]);
        }
    }
    return line;
}
}

using i18n::tr;
