// Modo de teste sem interface:
//   PrismaStrings.exe --render <modelo.nam|-> <ir.wav|-> <entrada.wav> <saida.wav> [ganho graves medios agudos brilho volume]
// Processa um WAV pela mesma cadeia de timbre do programa, para conferir o resultado medindo o audio.
#include <juce_audio_formats/juce_audio_formats.h>
#include "ToneChain.h"
#include "Analysis.h"

int runRender (const juce::StringArray& a, juce::String& log)
{
    if (a.size() < 5) { log = "uso: --render modelo|- ir|- entrada.wav saida.wav [6 valores]"; return 2; }
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (a[3])));
    if (! r) { log = "nao abri a entrada"; return 3; }
    const int n = (int) r->lengthInSamples;
    const double sr = r->sampleRate;
    juce::AudioBuffer<float> buf (1, n);
    r->read (&buf, 0, n, 0, true, false);

    ToneChain t;
    const int blk = 256;
    t.prepare (sr, blk);
    juce::String err;
    if (a[1] != "-" && ! t.loadModel (juce::File (a[1]), err)) { log = "NAM: " + err; return 4; }
    if (a[2] != "-") t.loadIR (juce::File (a[2]));
    ToneChain::Params p;
    if (a.size() >= 11)
    {
        p.ganhoDb = a[5].getFloatValue(); p.graves = a[6].getFloatValue(); p.medios = a[7].getFloatValue();
        p.agudos = a[8].getFloatValue(); p.brilho = a[9].getFloatValue(); p.volumeDb = a[10].getFloatValue();
        if (a.size() >= 12) p.ruido = a[11].getIntValue();
    }
    p.namOn = a[1] != "-";
    p.irOn = a[2] != "-";
    t.setParams (p);
    t.warmUp (sr, blk);

    auto* d = buf.getWritePointer (0);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int s = 0; s < n; s += blk)
        t.process (d + s, juce::jmin (blk, n - s));
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;

    juce::File out (a[4]);
    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1)
                                            .withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (! w) { log = "nao gravei a saida"; return 5; }
    w->writeFromAudioSampleBuffer (buf, 0, n);
    log = "ok | " + juce::String (n / sr, 2) + " s de audio processados em " + juce::String (ms, 0)
        + " ms (" + juce::String ((n / sr * 1000.0) / juce::jmax (1.0, ms), 1) + "x mais rapido que tempo real)"
        + (t.hasModel() ? " | NAM " + t.getModelName() + " @" + juce::String (t.getModelSampleRate()) : juce::String());
    return 0;
}

int runAnalyse (const juce::StringArray& a, juce::String& log)
{
    if (a.size() < 3) { log = "uso: --analyse entrada.wav saida.json"; return 2; }
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (a[1])));
    if (! r) { log = "nao abri a entrada"; return 3; }
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    double dsr = 0;
    auto mono = analysis::downmix (b.getArrayOfReadPointers(), b.getNumChannels(), b.getNumSamples(), r->sampleRate, dsr);
    auto res = analysis::analyse (mono, dsr);
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    o->setProperty ("bpm", res.bpm);
    juce::Array<juce::var> beats;
    for (double s : res.beats) beats.add (s);
    o->setProperty ("beats", beats);
    o->setProperty ("key", res.keyName());
    o->setProperty ("keyRoot", res.keyRoot);
    o->setProperty ("keyMinor", res.keyMinor);
    o->setProperty ("confidence", res.keyConfidence);
    o->setProperty ("ms", ms);
    o->setProperty ("encaixe", res.beatFit);
    o->setProperty ("confiavel", res.tempoReliable);
    juce::File (a[2]).replaceWithText (juce::JSON::toString (juce::var (o.get())));
    log = "ok | " + juce::String (res.bpm, 2) + " BPM | " + juce::String ((int) res.beats.size()) + " batidas | "
        + res.keyName() + " | " + juce::String (ms, 0) + " ms";
    return 0;
}
