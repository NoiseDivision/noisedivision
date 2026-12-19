// AlignTest: SAUCE instances in one process, as in a host. A kick (HERO) and a bass (BODY) that is out of phase with it.
#include "PluginProcessor.h"
#include "PluginEditor.h"
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }
struct Transport : juce::AudioPlayHead
{
    juce::int64 pos = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (pos); p.setBpm (120); p.setIsPlaying (playing); return p; }
};
static const double sr = 48000, kPi = 3.14159265358979;
// a kick: a 55 Hz body that drops from 110 Hz, every half second
static std::vector<float> kick (double secs, double f = 55)
{
    std::vector<float> v ((size_t) (sr * secs)); double ph = 0;
    for (size_t i = 0; i < v.size(); ++i) { const double t = std::fmod (i / sr, 0.5); if (t < 1 / sr) ph = 0; ph += 2 * kPi * (f + f * std::exp (-t * 60)) / sr; v[i] = (float) (0.6 * std::exp (-t * 7) * std::sin (ph)); }
    return v;
}
// a bass: notes of 0.45 s every half second, each starting at `phaseDeg`; `notes` in Hz, one per hit
static std::vector<float> bass (double secs, double phaseDeg, std::vector<double> notes = { 55 })
{
    std::vector<float> v ((size_t) (sr * secs));
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double tt = i / sr, t = std::fmod (tt, 0.5), f = notes[(size_t) (tt / 0.5) % notes.size()];
        const double env = std::min (1.0, t * 200) * std::min (1.0, (0.45 - t) * 100);
        v[i] = t < 0.45 ? (float) (0.4 * env * (std::sin (2 * kPi * f * t + phaseDeg * kPi / 180) + 0.3 * std::sin (2 * kPi * 2 * f * t + 2 * phaseDeg * kPi / 180))) : 0.0f;
    }
    return v;
}
struct Track { std::unique_ptr<SauceProcessor> p; std::vector<float> in, out; Transport tp; juce::int64 posOffset = 0; const std::vector<float>* side = nullptr; };
static void setup (Track& t, const char* role, bool align, bool power = true)
{
    t.p = std::make_unique<SauceProcessor>(); t.p->setParam ("link", juce::String (role) == "hero" ? 1.0f : 2.0f); t.p->setParam ("amount", 0);      // REDUCE 0: only ALIGN acts
    t.p->setParam ("align", align ? 1.0f : 0.0f); t.p->setParam ("power", power ? 1.0f : 0.0f); t.p->setPlayHead (&t.tp); t.p->prepareToPlay (sr, 512); t.out.assign (t.in.size(), 0.0f);
}
static void run (std::vector<Track*> tracks, bool playing = true, int block = 512)
{
    const int n = (int) tracks[0]->in.size(); juce::MidiBuffer midi;
    for (int s = 0; s < n; s += block)
    {
        const int len = std::min (block, n - s);
        for (auto* t : tracks)
        {
            juce::AudioBuffer<float> b (4, len); b.clear();
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, t->in.data() + s, len);
            if (t->side) for (int c = 2; c < 4; ++c) b.copyFrom (c, 0, t->side->data() + s, len);
            t->tp.pos = s + t->posOffset; t->tp.playing = playing; t->p->processBlock (b, midi);
            std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, t->out.begin() + s);
        }
    }
}
static double energyDb (const std::vector<float>& a, const std::vector<float>* b, double from)
{ double e = 0; for (size_t i = (size_t) (from * sr); i < a.size(); ++i) { const double v = a[i] + (b ? (*b)[i] : 0.0f); e += v * v; } return 10 * std::log10 (e / (a.size() - from * sr) + 1e-20); }
static const char* stateName (int s) { static const char* n[] = { "OFF", "NO ANCHOR", "WAITING", "LEARNING", "LOCKED", "LOCKED, NO CHANGE NEEDED" }; return n[juce::jlimit (0, 5, s)]; }

// kick + bass with the bass at `phaseDeg`: how much the sum gains from ALIGN, against the best possible (the bass at 0)
static double scenario (const char* label, double phaseDeg, std::vector<double> notes, bool sidechain, juce::int64 misreport = 0, bool expectGain = true)
{
    const double secs = 16; Track k, b; k.in = kick (secs); b.in = bass (secs, phaseDeg, notes); const auto ideal = bass (secs, 0, notes);
    setup (k, "hero", false); setup (b, "body", true);
    if (sidechain) b.side = &k.in; b.posOffset = misreport;
    run ({ &k, &b }, ! sidechain);
    const double before = energyDb (k.in, &b.in, 8), after = energyDb (k.out, &b.out, 8), best = energyDb (k.in, &ideal, 8), own = energyDb (b.out, nullptr, 8) - energyDb (b.in, nullptr, 8);
    auto& a = b.p->aligner;
    std::printf ("      %-44s %s%s: sum %+.1f dB (in phase would be %+.1f), bass level %+.2f dB, MATCH %+.1f dB, %s%.0f deg at 80 Hz\n", label, stateName (a.state.load()), a.usingSidechain.load() ? " via SIDECHAIN" : " via LINK",
                 after - before, best - before, own, a.matchDb.load(), a.flipped.load() ? "flipped, " : "", a.degAt80.load());
    check (a.state.load() >= sauce::Aligner::locked, juce::String (label) + ": it reaches a verdict within 16 s");
    if (expectGain) check (after - before > 0.6 * (best - before) - 0.3 && std::abs (own) < 0.15, juce::String (label) + ": most of the possible gain, and the bass's own level unchanged");
    return after - before;
}
// the window at a given width, ALIGN off: AlignTest out.png 1800   (for the website pictures)
static int windowAt (char** argv)
{
        SauceProcessor p; p.setParam ("link", 2.0f); p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); const int w = std::atoi (argv[2]);
        ed->setSize (w, juce::roundToInt (w * 760.0 / 1200.0));
        if (auto* t = dynamic_cast<SauceUI*> (ed->getChildComponent (0))) for (int i = 0; i < 12; ++i) t->tick();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os { juce::File (argv[1]) }; os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("window: %dx%d\n", img.getWidth(), img.getHeight()); return 0;
    }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 2) return windowAt (argv);
    {   // off: nothing is touched
        Track k, b; k.in = kick (6); b.in = bass (6, 180); setup (k, "hero", false); setup (b, "body", false); run ({ &k, &b });
        check (k.out == k.in && b.out == b.in, "ALIGN off: both tracks pass bit for bit");
    }
    {   // the HERO is never changed, with ALIGN on or off
        Track k, b; k.in = kick (6); b.in = bass (6, 180); setup (k, "hero", true); setup (b, "body", true); run ({ &k, &b });
        check (k.out == k.in, "the anchor (HERO) is never changed");
    }
    std::printf ("\n  no routing (LINK), the host playing:\n");
    scenario ("bass upside down (180 deg)", 180, { 55 }, false);
    scenario ("bass a quarter turn late (-90 deg)", -90, { 55 }, false);
    scenario ("bass 120 deg early", 120, { 55 }, false);
    scenario ("bass already in phase", 0, { 55 }, false);
    scenario ("moving bassline (55, 65, 49, 73 Hz), 180 deg", 180, { 55, 65.4, 49, 73.4 }, false);
    scenario ("moving bassline, -90 deg", -90, { 55, 65.4, 49, 73.4 }, false);
    std::printf ("\n  kick routed to the sidechain, the host stopped:\n");
    scenario ("bass upside down (180 deg)", 180, { 55 }, true);
    scenario ("bass 120 deg early", 120, { 55 }, true);
    std::printf ("\n  what a host that reports the wrong position would do (LINK, the bass's position off by 1024 samples = 21 ms):\n");
    {   // the lock is saved with the project: a reloaded copy corrects from the first block, with the host stopped
        const double secs = 16; Track k, b, c; k.in = kick (secs); b.in = bass (secs, 180, { 55 }); c.in = b.in;
        setup (k, "hero", false); setup (b, "body", true); run ({ &k, &b });
        juce::MemoryBlock mb; b.p->getStateInformation (mb);
        c.p = std::make_unique<SauceProcessor>(); c.p->setStateInformation (mb.getData(), (int) mb.getSize()); c.p->setPlayHead (&c.tp); c.p->prepareToPlay (sr, 512); c.out.assign (c.in.size(), 0.0f);
        run ({ &c }, false);
        double d = 0; for (size_t i = (size_t) (12 * sr); i < c.out.size(); ++i) d = std::max (d, (double) std::abs (c.out[i] - b.out[i]));
        double early = 0, earlyRef = 0; for (size_t i = 0; i < (size_t) (2 * sr); ++i) { early += (double) c.out[i] * k.in[i]; earlyRef += (double) c.in[i] * k.in[i]; }
        std::printf ("      reloaded: %s, last 4 s differ from the learned run by %.6f, kick x bass in the first 2 s: %+.3f before, %+.3f after\n", stateName (c.p->aligner.state.load()), d, earlyRef, early);
        check (c.p->aligner.state.load() == sauce::Aligner::locked && d < 1e-3 && early > earlyRef, "the lock is saved with the project and used from the first block after a reload");
    }
    const double wrong = scenario ("bass already in phase, position misreported", 0, { 55 }, false, 1024, false);
    std::printf ("      -> the sum changed by %+.1f dB although nothing needed fixing: this is the case to test in a real host\n", wrong);
    {   // nothing in common: a bass two octaves up never overlaps the kick's low end enough to matter
        Track k, b; k.in = kick (12); b.in = bass (12, 180, { 880 }); setup (k, "hero", false); setup (b, "body", true); run ({ &k, &b });
        std::printf ("\n      a part with no low end: %s, MATCH %+.1f dB\n", stateName (b.p->aligner.state.load()), b.p->aligner.matchDb.load());
        check (std::abs (energyDb (b.out, nullptr, 6) - energyDb (b.in, nullptr, 6)) < 0.1, "a part with no low end: level unchanged");
    }
    {   // no HERO anywhere
        Track b; b.in = bass (6, 180); setup (b, "body", true); run ({ &b });
        check (b.p->aligner.state.load() == sauce::Aligner::noAnchor && b.out == b.in, "no HERO in the group: NO ANCHOR, and the track passes untouched");
    }
    {   // block sizes, and SAUCE switched out
        Track k, b, k2, b2; k.in = k2.in = kick (12); b.in = b2.in = bass (12, 180); setup (k, "hero", false); setup (b, "body", true); run ({ &k, &b }, true, 512);
        setup (k2, "hero", false); setup (b2, "body", true); run ({ &k2, &b2 }, true, 64);
        const double d = std::abs ((energyDb (k.out, &b.out, 8) - energyDb (k.in, &b.in, 8)) - (energyDb (k2.out, &b2.out, 8) - energyDb (k2.in, &b2.in, 8)));
        check (d < 0.2, "block size 512 or 64: the same gain for the sum (difference " + juce::String (d, 3) + " dB)");
        Track k3, b3; k3.in = kick (6); b3.in = bass (6, 180); setup (k3, "hero", false); setup (b3, "body", true, false); run ({ &k3, &b3 });
        check (b3.out == b3.in, "SAUCE switched out (IN off): the track passes bit for bit");
    }
    {   // the sounds change after the lock (a new bass patch, the other way up): ALIGN notices and learns again by itself
        Track k, b; k.in = kick (32); b.in = bass (32, 180); const auto second = bass (32, 0);
        std::copy (second.begin() + (long) (14 * sr), second.end(), b.in.begin() + (long) (14 * sr));
        setup (k, "hero", false); setup (b, "body", true); run ({ &k, &b });
        const double mid = energyDb (std::vector<float> (k.out.begin(), k.out.begin() + (long) (13 * sr)), nullptr, 0);   // (unused level, keeps the vectors alive)
        juce::ignoreUnused (mid);
        auto tail = [] (const std::vector<float>& a, const std::vector<float>& c) { double e = 0; for (size_t i = (size_t) (26 * sr); i < a.size(); ++i) { const double v = a[i] + c[i]; e += v * v; } return 10 * std::log10 (e + 1e-20); };
        const double after = tail (k.out, b.out), plain = tail (k.in, b.in);
        std::printf ("      the bass turns over after 14 s: at the end the sum is %+.1f dB against no ALIGN (%s)\n", after - plain, stateName (b.p->aligner.state.load()));
        check (after - plain > -0.3, "the sounds change after the lock: ALIGN learns again and no longer works against the new sound");
    }
    {   // a HERO switched out with IN asks for nothing
        double cutOn = 0, cutOut = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            Track k, b; k.in = kick (8); b.in = bass (8, 0);
            setup (k, "hero", false, pass == 0); setup (b, "body", false); b.p->setParam ("amount", 9); run ({ &k, &b });
            (pass == 0 ? cutOn : cutOut) = energyDb (b.out, nullptr, 4) - energyDb (b.in, nullptr, 4);
        }
        std::printf ("      the bass under a kick: %+.2f dB with the HERO in, %+.2f dB with the HERO switched out\n", cutOn, cutOut);
        check (cutOn < -0.5 && std::abs (cutOut) < 0.05, "a HERO switched out with IN asks for nothing");
    }
    {   // bypassed by the host: untouched, still delayed by the reported latency, and no longer asking for room
        Track h; h.in = bass (4, 0); h.p = std::make_unique<SauceProcessor>(); h.p->setParam ("link", 1.0f); h.p->setParam ("quality", 1.0f); h.p->prepareToPlay (sr, 512); h.out.assign (h.in.size(), 0.0f);
        const int lat = h.p->getLatencySamples(); juce::MidiBuffer midi;
        for (int s0 = 0; s0 + 512 <= (int) h.in.size(); s0 += 512)
        {
            juce::AudioBuffer<float> bb (4, 512); bb.clear(); for (int c = 0; c < 2; ++c) bb.copyFrom (c, 0, h.in.data() + s0, 512);
            h.p->processBlockBypassed (bb, midi); std::copy (bb.getReadPointer (0), bb.getReadPointer (0) + 512, h.out.begin() + s0);
        }
        double d = 0; for (size_t i = (size_t) sr; i + 1024 < h.in.size(); ++i) d = std::max (d, (double) std::abs (h.out[i] - h.in[i - (size_t) lat]));
        const auto& sl = sauce::LinkBoard::get().slots[(size_t) h.p->engine.slot()];
        check (lat > 0 && d < 1e-6 && sl.role.load() == 0, "host bypass in SLOW-COOKED: the dry sound, delayed by the reported latency (" + juce::String (lat) + " samples), and off the board");
    }
    if (argc > 1)
    {   // the window, with ALIGN locked: AlignTest out.png
        Track k, b; k.in = kick (12); b.in = bass (12, 180); setup (k, "hero", false); setup (b, "body", true); b.p->setParam ("amount", 6); run ({ &k, &b });
        std::unique_ptr<juce::AudioProcessorEditor> ed (b.p->createEditor());
        if (auto* t = dynamic_cast<SauceUI*> (ed->getChildComponent (0))) for (int i = 0; i < 12; ++i) { run ({ &k, &b }); t->tick(); }
        ed->getChildComponent (0)->resized();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os { juce::File (argv[1]) }; os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("window: %dx%d\n", img.getWidth(), img.getHeight());
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails); return fails ? 1 : 0;
}
