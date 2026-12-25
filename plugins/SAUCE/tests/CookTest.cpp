// CookTest outDir: when does the cut land? A short kick (HERO) every half second, a steady 70 Hz tone (BODY) that must make room.
// QUICK and SLOW-COOKED, linked (no routing) and with the kick on the sidechain. As in a host, a track that reports latency
// is fed its sound (and its sidechain) early by that latency. Writes the BODY's input and output as raw floats for analysis.
#include "PluginProcessor.h"
static const double sr = 48000, kPi = 3.14159265358979;
struct Transport : juce::AudioPlayHead
{
    juce::int64 pos = 0;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (pos); p.setBpm (120); p.setIsPlaying (true); return p; }
};
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; if (argc < 2) return 1;
    const int n = (int) (sr * 12); std::vector<float> kick ((size_t) n), body ((size_t) n); double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = std::fmod (i / sr, 0.5); if (t < 1 / sr) ph = 0; ph += 2 * kPi * (55 + 55 * std::exp (-t * 60)) / sr;
        kick[(size_t) i] = (float) (0.7 * std::exp (-t * 25) * std::sin (ph)); body[(size_t) i] = (float) (0.3 * std::sin (2 * kPi * 70 * i / sr));
    }
    for (int quality = 0; quality < 2; ++quality) for (int side = 0; side < 2; ++side)
    {
        SauceProcessor h, b; Transport th, tb; juce::MidiBuffer midi;
        h.setParam ("link", 1); b.setParam ("link", side ? 0.0f : 2.0f);
        for (auto* p : { &h, &b }) p->setParam ("mode", 0);
        b.setParam ("quality", (float) quality); b.setParam ("amount", 12); b.setParam ("range", 18); b.setParam ("attack", 1); b.setParam ("release", 60); b.setParam ("sens", 80);
        h.setPlayHead (&th); b.setPlayHead (&tb); h.prepareToPlay (sr, 256); b.prepareToPlay (sr, 256);
        const int lat = b.getLatencySamples(); std::vector<float> out ((size_t) n, 0.0f);
        for (int s = 0; s + 256 <= n; s += 256)
        {
            juce::AudioBuffer<float> hb (4, 256), bb (4, 256); hb.clear(); bb.clear();
            for (int c = 0; c < 2; ++c) hb.copyFrom (c, 0, kick.data() + s, 256);
            for (int i = 0; i < 256; ++i)
            {
                const int k = s + i + lat;                         // fed early by the reported latency
                const float x = k < n ? body[(size_t) k] : 0.0f, q = (side && k < n) ? kick[(size_t) k] : 0.0f;
                bb.setSample (0, i, x); bb.setSample (1, i, x); bb.setSample (2, i, q); bb.setSample (3, i, q);
            }
            th.pos = tb.pos = s; h.processBlock (hb, midi); b.processBlock (bb, midi);
            std::copy (bb.getReadPointer (0), bb.getReadPointer (0) + 256, out.begin() + s);       // (out[s] is the body at song time s)
        }
        const auto name = juce::String (quality ? "slow" : "quick") + (side ? "-sidechain" : "-link");
        juce::File (argv[1]).getChildFile (name + ".f32").replaceWithData (out.data(), out.size() * sizeof (float));
        std::printf ("%s: latency %d, PEAK ADDED %+.2f dB (%s)\n", name.toRawUTF8(), lat, (double) b.engine.peakDb.load(), b.engine.peakOk.load() ? "measured" : "nothing yet");
    }
    juce::File (argv[1]).getChildFile ("body.f32").replaceWithData (body.data(), body.size() * sizeof (float));
    juce::File (argv[1]).getChildFile ("kick.f32").replaceWithData (kick.data(), kick.size() * sizeof (float));
    return 0;
}
