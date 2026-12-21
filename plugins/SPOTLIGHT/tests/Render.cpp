// SpotRender in.wav out.wav [preset=NAME] [bpm=150] [id=value ...]   one file through SPOTLIGHT (for listening)
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { for (auto& f : spot::factory()) std::printf ("%s\t%s\n", f.cat, f.name); return 1; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String::fromUTF8 (argv[1]))));
    if (! r) return 2;
    const double sr = r->sampleRate; const int len = (int) r->lengthInSamples, n = len + (int) (3 * sr);
    juce::AudioBuffer<float> buf (2, n); buf.clear();
    juce::AudioBuffer<float> in ((int) r->numChannels, len); r->read (&in, 0, len, 0, true, true);
    for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, len);
    struct Head : juce::AudioPlayHead { double bpm = 120; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setIsPlaying (true); return i; } } head;
    SpotlightProcessor p; p.setPlayHead (&head);
    for (int i = 3; i < argc; ++i)
    {
        const auto a = juce::String::fromUTF8 (argv[i]); const auto k = a.upToFirstOccurrenceOf ("=", false, false), v = a.fromFirstOccurrenceOf ("=", false, false);
        if (k == "bpm") head.bpm = v.getDoubleValue(); else if (k == "listen") p.listen = v.getIntValue(); else if (k == "preset") { if (! p.loadPreset (v)) { std::printf ("no preset %s\n", v.toRawUTF8()); return 3; } } else p.setParam (k, v.getFloatValue());
    }
    p.prepareToPlay (sr, 512); juce::MidiBuffer m;
    std::vector<float> g1, g2, lim, ess, plo, ride, res; const bool stats = juce::SystemStats::getEnvironmentVariable ("SPOT_STATS", "").isNotEmpty();
    const auto dumpPath = juce::SystemStats::getEnvironmentVariable ("SPOT_DUMP", ""); std::vector<float> dump, dbg[3];      // the de-esser's gain reduction, one value per 64 samples
    for (int s = 0; s < n; s += 64)
    {
        juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), 2, s, juce::jmin (64, n - s)); p.processBlock (blk, m);
        if (dumpPath.isNotEmpty()) { dump.push_back (p.meters().essDb.load()); for (int k = 0; k < 3; ++k) dbg[k].push_back (p.meters().dbg[k].load()); }
        if (stats && p.meters().voice.load() > 0.3f) { g1.push_back (p.meters().gr1Db.load()); g2.push_back (p.meters().gr2Db.load()); lim.push_back (p.meters().limDb.load()); ess.push_back (p.meters().essDb.load()); plo.push_back (p.meters().ploDb.load()); res.push_back (p.meters().resDb.load()); ride.push_back (p.meters().rideDb.load()); }
    }
    if (dumpPath.isNotEmpty()) { juce::File (dumpPath).replaceWithData (dump.data(), dump.size() * sizeof (float)); for (int k = 0; k < 3; ++k) juce::File (dumpPath + juce::String (k)).replaceWithData (dbg[k].data(), dbg[k].size() * sizeof (float)); }
    if (stats && ! g1.empty())
    {
        auto pr = [] (const char* name, std::vector<float> v) { std::sort (v.begin(), v.end()); int over = 0; for (auto x : v) if (x > 0.5f) ++over;
            std::printf ("  %-18s median %5.1f dB  95th %5.1f dB  max %5.1f dB  working %3.0f %% of the time\n", name, v[v.size() / 2], v[v.size() * 95 / 100], v.back(), 100.0 * over / (double) v.size()); };
        pr ("fast compressor", g1); pr ("slow compressor", g2); pr ("de-esser", ess); pr ("limiter", lim); pr ("de-plosive", plo); pr ("resonances (sum)", res); { auto v = ride; std::sort (v.begin(), v.end()); std::printf ("  level riding       from %+.1f to %+.1f dB (5th to 95th)\n", v[v.size() / 20], v[v.size() * 19 / 20]); } std::printf ("  level match %+.1f dB\n", p.meters().matchDb.load());
    }
    juce::File out (juce::String::fromUTF8 (argv[2])); out.deleteFile(); juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, n); std::printf ("latency %d, key %s\n", p.getLatencySamples(), p.keyText().toRawUTF8());
    return 0;
}
