// AzBench: how much CPU AZIMOTH needs on this machine, for sessions of many tracks. Run it on the Mac / PC you mix on:
//     AzBench               the full set (about 2 to 4 minutes)
//     AzBench quick         fewer tracks (under a minute)
//     AzBench only N [T] [S] just scenario N (1 = the first in the table), with T tracks for S seconds (for a profiler)
// It prints a table and writes AZIMOTH-bench-<computer>.txt beside itself. Everything runs on ONE core, block by block as a
// host would at 48 kHz / 256 samples; a DAW spreads tracks over its cores, so "tracks per core" is the useful number.
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

namespace
{
struct Scenario
{
    juce::String name; int tracks; std::function<void (AzimothProcessor&, int)> setup; int tailBus = 0;   // tailBus: one more copy set to TAIL
    juce::AudioChannelSet layout = juce::AudioChannelSet::stereo();
};

// one run: every copy linked into ROOM 1 (as in a session), placed round the circle, fed its own noise; the time spent in
// processBlock, summed over the copies
double run (const Scenario& sc, double seconds, double sr, int block)
{
    std::vector<std::unique_ptr<AzimothProcessor>> ps;
    const int total = sc.tracks + sc.tailBus;
    for (int i = 0; i < total; ++i)
    {
        auto p = std::make_unique<AzimothProcessor>();
        if (sc.layout != juce::AudioChannelSet::stereo())
        {
            auto lay = p->getBusesLayout(); lay.outputBuses.getReference (0) = sc.layout;
            if (! p->setBusesLayout (lay)) return -1;
        }
        p->setParam ("link", 1);
        p->setParam ("az", (float) (-150 + 300.0 * i / juce::jmax (1, total - 1)));
        p->setParam ("dist", (float) (1.0 + 6.0 * ((i * 7) % 11) / 10.0));
        sc.setup (*p, i);
        if (i >= sc.tracks) p->setParam ("roomUse", 3);                     // the shared TAIL bus
        p->prepareToPlay (sr, block);
        ps.push_back (std::move (p));
    }
    for (auto& p : ps) p->tickLink();
    for (auto& p : ps) p->tickLink();
    for (auto& p : ps)
        if (az::convMode ((int) p->param ("mode")))
            for (int t = 0; t < 600 && ! p->convReady(); ++t) { juce::Thread::sleep (10); p->tickLink(); }

    const int outCh = sc.layout.size();
    juce::AudioBuffer<float> buf (juce::jmax (2, outCh), block);
    juce::MidiBuffer midi;
    juce::Random rnd (7);
    const int blocks = (int) (seconds * sr / block);
    double spent = 0;
    for (int b = 0; b < blocks; ++b)
        for (auto& p : ps)
        {
            buf.clear();
            for (int c = 0; c < 2; ++c)
            {
                auto* d = buf.getWritePointer (c);
                for (int s = 0; s < block; ++s) d[s] = (rnd.nextFloat() * 2 - 1) * ((b / 40) % 2 ? 0.25f : 0.02f);   // phrases and gaps
            }
            const auto t0 = juce::Time::getHighResolutionTicks();
            p->processBlock (buf, midi);
            spent += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
        }
    return spent;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool quick = argc > 1 && juce::String (argv[1]) == "quick";
    const double sr = 48000; const int block = 256; const double secs = quick ? 3.0 : 6.0;
    auto mode = [] (int m) { return [m] (AzimothProcessor& p, int) { p.setParam ("mode", (float) m); }; };
    auto with = [] (int m, std::function<void (AzimothProcessor&)> f) { return [m, f] (AzimothProcessor& p, int) { p.setParam ("mode", (float) m); f (p); }; };
    const int many = quick ? 16 : 32, lots = quick ? 16 : 64;

    std::vector<Scenario> list {
        { "HALL, headphones, ROOM, 1 track",          1,    mode (az::Hall) },
        { "HALL, headphones, ROOM",                   many, mode (az::Hall) },
        { "HALL, headphones, ROOM, ECO",              many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("eco", 1); }) },
        { "HALL, EARLY on each + one TAIL bus",       many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("roomUse", 1); }), 1 },
        { "HALL, EARLY + ECO + one TAIL bus",         many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("roomUse", 1); p.setParam ("eco", 1); }), 1 },
        { "HALL, DRY placement only",                 many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("roomUse", 2); }) },
        { "HALL, speakers",                           many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("render", 1); }) },
        { "HALL, mics ORTF",                          many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("render", 2); p.setParam ("micSetup", 1); }) },
        { "HALL, mics DECCA TREE",                    many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("render", 2); p.setParam ("micSetup", 5); }) },
        { "HALL, DECCA + OUTRIGGERS + AMBIENT",       many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("render", 2); p.setParam ("micSetup", 5); p.setParam ("micOut", -4); p.setParam ("micAmb", -8); }) },
        { "ROOM, headphones, ROOM",                   many, mode (az::Room) },
        { "HALL, HORSESHOE shape",                    many, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("shape", (float) az::Horseshoe); }) },
        { "PLATE",                                    many, mode (az::PlateM) },
        { "SWELL (convolution)",                      quick ? 4 : 8, mode (az::SwellM) },
        { "CLASSIC HALL (on a send)",                 quick ? 4 : 8, with (az::Hall, [] (AzimothProcessor& p) { p.setParam ("place", 1); }) },
        { "HALL, headphones, ROOM (big session)",     lots, mode (az::Hall) },
    };
    if (! quick)
    {
        Scenario s { "HALL, 7.1.4 out", 8, mode (az::Hall) }; s.layout = juce::AudioChannelSet::create7point1point4(); list.push_back (s);
    }

    if (argc > 2 && juce::String (argv[1]) == "only")
    {   // one scenario, for a profiler
        const int n = juce::jlimit (1, (int) list.size(), juce::String (argv[2]).getIntValue());
        auto sc = list[(size_t) n - 1];
        if (argc > 3) sc.tracks = juce::jmax (1, juce::String (argv[3]).getIntValue());
        const double s = argc > 4 ? juce::String (argv[4]).getDoubleValue() : 3.0;
        const double t = run (sc, s, sr, block);
        std::printf ("%s: %.2f %% of a core per track\n", sc.name.toRawUTF8(), t / s / (sc.tracks + sc.tailBus) * 100.0);
        return 0;
    }
    juce::String rep;
    rep << "AZIMOTH CPU bench  (48 kHz, 256-sample blocks, one core, " << juce::String (secs, 0) << " s of audio per run)\n";
    rep << "Computer: " << juce::SystemStats::getComputerName() << "  |  " << juce::SystemStats::getCpuModel() << "  |  "
        << juce::SystemStats::getNumPhysicalCpus() << " cores (" << juce::SystemStats::getNumCpus() << " threads)  |  "
        << juce::SystemStats::getOperatingSystemName() << "\n";
    rep << "Date: " << juce::Time::getCurrentTime().toString (true, true) << "\n\n";
    rep << juce::String ("Scenario").paddedRight (' ', 44) << juce::String ("tracks").paddedLeft (' ', 7) << juce::String ("% core/track").paddedLeft (' ', 14)
        << juce::String ("tracks/core").paddedLeft (' ', 13) << juce::String ("x real time").paddedLeft (' ', 13) << "\n";
    std::printf ("%s", rep.toRawUTF8()); std::fflush (stdout);
    for (auto& sc : list)
    {
        const double t = run (sc, secs, sr, block);
        juce::String line = sc.name.paddedRight (' ', 44);
        if (t < 0) line << "   (this output layout isn't available)\n";
        else
        {
            const int n = sc.tracks + sc.tailBus;
            const double perTrack = t / secs / n * 100.0;          // % of one core, per copy
            line << juce::String (n).paddedLeft (' ', 7) << juce::String (perTrack, 2).paddedLeft (' ', 14)
                 << juce::String (juce::roundToInt (100.0 / juce::jmax (1e-6, perTrack))).paddedLeft (' ', 13)
                 << juce::String (secs / juce::jmax (1e-9, t), 1).paddedLeft (' ', 13) << "\n";
        }
        rep << line; std::printf ("%s", line.toRawUTF8()); std::fflush (stdout);
    }
    rep << "\nHow to read it: '% core/track' is one AZIMOTH copy's share of one core. 'tracks/core' is how many copies one core runs\n"
           "in real time with nothing else on it (leave headroom: a session also runs other plugins). 'x real time' is the whole\n"
           "run (all its copies) against the clock.\n";
    const auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("AZIMOTH-bench-" + juce::File::createLegalFileName (juce::SystemStats::getComputerName()) + ".txt");
    if (f.replaceWithText (rep)) std::printf ("\nSaved: %s\n", f.getFullPathName().toRawUTF8());
    return 0;
}
