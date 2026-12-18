// AzRender: one file through AZIMOTH (for preset matching).  AzRender in.wav out.wav [preset=NAME] [id=value ...]
// Presets load first, then the values; the output keeps 4 s of tail.
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 2 && juce::String (argv[1]) == "--info")
    {   // each factory preset: its name, decay / reverb EQ bands used, mode, decay, size, width, diffusion, pre-delay
        for (auto& f : az::factoryPresets())
            std::printf ("%s\t%d\t%d\t%d\t%.3f\t%.3f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\n", az::nameOf (f).toRawUTF8(), (int) f.decayEq.size(), (int) f.postEq.size(), f.mode, f.decay, f.size, f.width, f.diffusion, f.predelay, f.lowcut, f.hicut);
        return 0;
    }
    if (argc < 3) { std::printf ("AzRender in out [preset=NAME] [id=value ...]\n"); return 1; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String::fromUTF8 (argv[1]))));
    if (! r) return 2;
    const double sr = r->sampleRate; const int len = (int) r->lengthInSamples, n = len + (int) (4 * sr);
    juce::AudioBuffer<float> buf (2, n); buf.clear();
    juce::AudioBuffer<float> in ((int) r->numChannels, len); r->read (&in, 0, len, 0, true, true);
    for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, len);
    AzimothProcessor p; p.setParam ("link", 0);
    for (int i = 3; i < argc; ++i)
    {
        const auto a = juce::String::fromUTF8 (argv[i]);
        const auto k = a.upToFirstOccurrenceOf ("=", false, false), v = a.fromFirstOccurrenceOf ("=", false, false);
        if (k == "preset") { if (! p.loadPreset (v)) { std::printf ("no preset %s\n", v.toRawUTF8()); return 3; } }
        else if (k == "ir") p.setIrPath (v);
        else p.setParam (k, v.getFloatValue());
    }
    p.prepareToPlay (sr, 512);
    p.tickLink();
    if (az::convMode ((int) p.param ("mode")))
    {   // IR / SWELL / REVERSE: wait for the convolution to be built (and the convolver to take it)
        for (int t = 0; t < 600 && ! p.convReady(); ++t) { juce::Thread::sleep (10); p.tickLink(); }
        juce::Thread::sleep (400);
        std::printf ("latency %d samples\n", p.getLatencySamples());
    }
    juce::MidiBuffer m;
    for (int s = 0; s < n; s += 512) { juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), 2, s, juce::jmin (512, n - s)); p.processBlock (blk, m); }
    juce::File out (juce::String::fromUTF8 (argv[2])); out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), sr, 2, 32, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, n);
    return 0;
}
