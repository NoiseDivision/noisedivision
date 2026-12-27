// ALLIGATER's cost: CPU for each lane alone, all lanes, the bands, at 48 and 96 kHz; memory for one instance.
// Prints one line per case: the time to process 10 s of stereo music, as a share of real time.
#include "Feed.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <cstdlib>

static long rssKb()
{
    std::ifstream f ("/proc/self/status"); std::string k;
    while (f >> k) { if (k == "VmRSS:") { long v; f >> v; return v; } std::string rest; std::getline (f, rest); }
    return 0;
}

struct Case { const char* name; int band; int lane; bool all; bool bands; bool extras; };

static double cost (double sr, const Case& c, int block)
{
    AlligaterProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, block); p.applyPreset (0);
    for (int b = 0; b < ag::kBands; ++b) for (int l = 0; l < ag::kLanes; ++l) if (ag::laneInBand (b, l))
    {
        bool on = c.all ? (c.bands ? b != ag::All : b == ag::All) : (b == c.band && l == c.lane);
        if (c.all && ! c.bands && b == ag::All) on = true;
        p.setParam (AlligaterProcessor::onId (b, l).toRawUTF8(), on ? 1.0f : 0.0f);
    }
    if (c.bands) for (int l = 0; l < ag::kLanes; ++l) if (ag::laneInBand (ag::All, l)) p.setParam (AlligaterProcessor::onId (ag::All, l).toRawUTF8(), l == ag::Time ? 1.0f : 0.0f);
    for (int s = 0; s < ag::kSlots; ++s) { auto sh = ag::wave (1, 0.5, 0.1f, 0.9f, 4); p.setCurve (s, sh); }   // a curve that moves in every slot
    if (c.extras) { p.setParam ("ghost", 1); p.setParam ("follow", 1); p.setParam ("varEvery", 1); p.setParam ("chainOn", 1); p.setParam ("filterType", 0.5f); }
    pump (50);
    const int n = (int) (sr * 10);
    auto L = saws (n, 1, sr), R = saws (n, 2, sr);
    { auto l2 = L, r2 = R; l2.resize ((size_t) (sr)); r2.resize ((size_t) (sr)); run (p, h, l2, r2, block, sr); }   // warm up
    const auto t0 = std::chrono::steady_clock::now();
    run (p, h, L, R, block, sr);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return secs / 10.0 * 100.0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2) { const double sr = std::atof (argv[2]); const long before = rssKb(); std::vector<std::unique_ptr<AlligaterProcessor>> v;   // (memory, in a fresh process)
        for (int i = 0; i < 8; ++i) { v.push_back (std::make_unique<AlligaterProcessor>()); v.back()->prepareToPlay (sr, 512); }
        std::printf ("memory at %6.0f Hz: %.2f MB per instance (8 instances, prepared, resident)\n", sr, (double) (rssKb() - before) / 8 / 1024); return 0; }
    if (argc > 1) { std::printf ("profile: %.3f %%\n", cost (48000, { "", 0, 0, true, true, true }, 512)); return 0; }   // (one case, for a profiler)
    const char* lanes[] = { "GATE", "DUCK", "FILTER", "TIME", "WIDTH", "CRUSH" };
    for (double sr : { 48000.0, 96000.0 })
    {
        std::printf ("---- %.0f Hz, 512-sample blocks (%% of one core, real time)\n", sr);
        std::printf ("%-28s %6.3f %%\n", "nothing on", cost (sr, { "", -1, -1, false, false, false }, 512));
        for (int l = 0; l < ag::kLanes; ++l) { char nm[64]; std::snprintf (nm, sizeof nm, "%s alone", lanes[l]); std::printf ("%-28s %6.3f %%\n", nm, cost (sr, { nm, ag::All, l, false, false, false }, 512)); }
        std::printf ("%-28s %6.3f %%\n", "all six lanes", cost (sr, { "", 0, 0, true, false, false }, 512));
        std::printf ("%-28s %6.3f %%\n", "all lanes in 3 bands", cost (sr, { "", 0, 0, true, true, false }, 512));
        std::printf ("%-28s %6.3f %%\n", "bands + ghost/follow/var", cost (sr, { "", 0, 0, true, true, true }, 512));
        std::printf ("%-28s %6.3f %%\n", "same, 32-sample blocks", cost (sr, { "", 0, 0, true, true, true }, 32));
    }
    return 0;
}
