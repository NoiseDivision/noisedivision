// TarRender in.wav out.wav [preset=NAME] [id=value ...] [listen=1]   one file through TARNISH (for listening)
#include "Common.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { for (auto& f : tar::factory()) std::printf ("%s\t%s\n", f.cat, f.name); return 1; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String::fromUTF8 (argv[1]))));
    if (! r) return 2;
    const double sr = r->sampleRate; const int len = (int) r->lengthInSamples, n = len + (int) (3 * sr);
    juce::AudioBuffer<float> buf (2, n); buf.clear();
    juce::AudioBuffer<float> in ((int) r->numChannels, len); r->read (&in, 0, len, 0, true, true);
    for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, len);
    TarnishProcessor p;
    for (int i = 3; i < argc; ++i)
    {
        const auto a = juce::String::fromUTF8 (argv[i]); const auto k = a.upToFirstOccurrenceOf ("=", false, false), v = a.fromFirstOccurrenceOf ("=", false, false);
        if (k == "listen") p.listen = v.getIntValue(); else if (k == "preset") { if (! p.loadPreset (v)) { std::printf ("no preset %s\n", v.toRawUTF8()); return 3; } } else p.setParam (k, v.getFloatValue());
    }
    runThrough (p, buf, sr, 256);
    juce::File out (juce::String::fromUTF8 (argv[2])); out.deleteFile(); juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, n); std::printf ("level match %+.1f dB\n", p.meters().matchDb.load());
    return 0;
}
