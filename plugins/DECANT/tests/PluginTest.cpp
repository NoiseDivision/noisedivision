// DECANT as a host sees it, with ready-made stems (no model needed). Prints one line per check; "ALL OK" at the end.
#include "PluginEditor.h"
#include <cstdio>
#include <map>
#include <climits>
#include <chrono>
#include <thread>

static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.4f, %.4f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Head : juce::AudioPlayHead
{
    long long pos = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (pos); p.setIsPlaying (playing); return p; }
};

// a little song with four clear parts: kick and hats, a bass line, chords, a voice-like line with gaps
static std::shared_ptr<dc::Song> makeSong (double sr, double seconds, double vocalDb = 0, double bassDb = 0)
{
    auto s = std::make_shared<dc::Song>(); s->sr = sr; s->n = (long) (sr * seconds);
    for (auto& v : s->stem) v.assign ((size_t) (2 * s->n), 0.0f);
    s->mix.assign ((size_t) (2 * s->n), 0.0f);
    unsigned h = 777; double pb = 0, pc[3] = { 0, 0.2, 0.4 }, pv = 0, pv2 = 0;
    const double gv = std::pow (10.0, vocalDb / 20), gb = std::pow (10.0, bassDb / 20);
    for (long i = 0; i < s->n; ++i)
    {
        const double t = i / sr, beat = std::fmod (t, 0.5);
        h = h * 1664525u + 1013904223u; const double nz = (h >> 8) / 8388608.0 - 1.0;
        const double drums = 0.7 * std::exp (-beat * 18) * std::sin (2 * dc::kPi * (50 + 90 * std::exp (-beat * 40)) * beat) + (std::fmod (t + 0.25, 0.5) < 0.03 ? 0.25 : 0.0) * nz;
        const double bf = std::fmod (t, 2.0) < 1.0 ? 55 : 73.4; pb += bf / sr; pb -= std::floor (pb);
        const double bass = gb * 0.35 * (2 * pb - 1) * (std::fmod (t, 0.25) < 0.2 ? 1.0 : 0.2);
        double other = 0; const double cf[3] = { 330, 415, 494 }; for (int v = 0; v < 3; ++v) { pc[v] += cf[v] / sr; pc[v] -= std::floor (pc[v]); other += 0.08 * std::sin (2 * dc::kPi * pc[v]); }
        const bool sing = std::fmod (t, 4.0) < 2.8; const double vf = 220 + 30 * std::sin (2 * dc::kPi * 0.5 * t);
        pv += vf / sr; pv -= std::floor (pv); pv2 += 5 * vf / sr; pv2 -= std::floor (pv2);
        const double voice = sing ? gv * 0.18 * (std::sin (2 * dc::kPi * pv) * 0.4 + std::sin (2 * dc::kPi * pv2) * 0.6) : 0.0;
        const double part[4] = { drums, bass, other, voice };
        for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c) { const float v = (float) (part[k] * (c == 0 ? 1.0 : 0.97)); s->stem[(size_t) k][(size_t) (2 * i + c)] = v; s->mix[(size_t) (2 * i + c)] += v; }
    }
    return s;
}

// plays the song's mix through the plugin from timeline position `from`, in blocks; returns the output
static std::vector<float> play (DecantProcessor& p, Head& head, const std::vector<float>& mix, long from, long n, int block, long long timeline)
{
    std::vector<float> out ((size_t) (2 * n)); juce::MidiBuffer m;
    for (long i = 0; i < n; i += block)
    {   const int b = (int) std::min ((long) block, n - i); juce::AudioBuffer<float> buf (2, b);
        for (int j = 0; j < b; ++j) { buf.setSample (0, j, mix[(size_t) (2 * (from + i + j))]); buf.setSample (1, j, mix[(size_t) (2 * (from + i + j) + 1)]); }
        head.pos = timeline + i; p.processBlock (buf, m);
        for (int j = 0; j < b; ++j) { out[(size_t) (2 * (i + j))] = buf.getSample (0, j); out[(size_t) (2 * (i + j) + 1)] = buf.getSample (1, j); } }
    return out;
}
static double maxDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0)
{ double d = 0; for (size_t i = from; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }
static void settle (DecantProcessor& p) { p.session.settingsChanged (p.settingsNow(), p.useReference()); pump (300); for (int i = 0; i < 400 && p.session.busy(); ++i) pump (50); }
// each stem's gain in the output (least squares on the true stems), dB
static std::array<double, 4> landed (const dc::Song& s, const std::vector<float>& out, long from, long n)
{
    double A[4][4] {}, y[4] {};
    for (long i = from; i < from + n; ++i) for (int c = 0; c < 2; ++c)
    {   double x[4]; for (int k = 0; k < 4; ++k) x[k] = s.stem[(size_t) k][(size_t) (2 * i + c)];
        for (int r = 0; r < 4; ++r) { y[r] += x[r] * out[(size_t) (2 * i + c)]; for (int k = 0; k < 4; ++k) A[r][k] += x[r] * x[k]; } }
    for (int r = 0; r < 4; ++r) { const double piv = A[r][r]; for (int k = 0; k < 4; ++k) A[r][k] /= piv; y[r] /= piv;
        for (int q = 0; q < 4; ++q) if (q != r) { const double f = A[q][r]; for (int k = 0; k < 4; ++k) A[q][k] -= f * A[r][k]; y[q] -= f * y[r]; } }
    std::array<double, 4> g {}; for (int k = 0; k < 4; ++k) g[(size_t) k] = 20 * std::log10 (std::max (1e-9, y[k])); return g;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 44100; const double secs = 24; const auto song = makeSong (sr, secs); const long n = song->n;
    {   // no song yet: every sample untouched
        DecantProcessor p; Head head; p.setPlayHead (&head); p.prepareToPlay (sr, 512);
        const auto out = play (p, head, song->mix, 0, (long) sr * 2, 512, 0);
        check (maxDiff (out, std::vector<float> (song->mix.begin(), song->mix.begin() + (long) (4 * sr))) == 0.0, "no song: every sample untouched");
    }
    { DecantProcessor d; check (d.param ("range") == 3.0f && d.param ("guard") > 0.5f, "defaults: RANGE 3 dB, PEAK GUARD on", d.param ("range")); }
    {   // hosts know a parameter by a number JUCE makes from its ID: two IDs with the same number and the host mixes them up ("ueq0on" and "ueq0q0" did)
        DecantProcessor d; std::map<int, juce::String> seen; int clash = 0;
        for (auto* q : d.getParameters()) if (auto* r = dynamic_cast<juce::HostedAudioProcessorParameter*> (q))
        {   const int h = r->getParameterID().hashCode() & 0x7fffffff; if (seen.count (h)) { ++clash; std::printf ("  same number: %s, %s\n", seen[h].toRawUTF8(), r->getParameterID().toRawUTF8()); } seen[h] = r->getParameterID(); }
        check (clash == 0 && seen.size() > 80, "every parameter has its own number", clash, (double) seen.size());
    }
    DecantProcessor p; Head head; p.setPlayHead (&head); p.prepareToPlay (sr, 512);
    p.setParam ("guard", 0);                                         // (the exact checks first; the peak guard has its own below)
    p.session.adoptSong (song, 1000, "Test song"); pump (200);
    {   // nothing asked: the output is the song exactly
        p.setParam ("amount", 0); for (int k = 0; k < 4; ++k) p.setParam (DecantProcessor::stemId ("trim", k), 0); settle (p);
        const auto out = play (p, head, song->mix, 0, n, 512, 1000);
        check (maxDiff (out, song->mix) < 1e-6, "amount 0, no trims: the output is the song", maxDiff (out, song->mix));
        check (p.session.inSync(), "the stems are in sync with the timeline");
    }
    {   // vocals +3, bass -2, plain gains
        p.setParam ("amount", 100); p.setParam ("target", 1); p.setParam ("room", 0); p.setParam ("eq", 0);
        p.setParam ("trim3", 3); p.setParam ("trim1", -2); settle (p);
        const auto out = play (p, head, song->mix, 0, n, 512, 1000);
        const auto g = landed (*song, out, (long) sr, n - 2 * (long) sr);
        const auto v = p.session.view();
        check (std::abs ((g[3] - g[0]) - 3.0) < 0.25 && std::abs ((g[1] - g[0]) + 2.0) < 0.25, "plain gains: vocals +3 and bass -2 against the drums", g[3] - g[0], g[1] - g[0]);
        double ei = 0, eo = 0; for (size_t i = 0; i < out.size(); ++i) { ei += (double) song->mix[i] * song->mix[i]; eo += (double) out[i] * out[i]; }
        check (std::abs (10 * std::log10 (eo / ei)) < 0.8, "the song stays about as loud", 10 * std::log10 (eo / ei));
        check (v.plan.roomTotal == 0 && v.plan.boostTotal > 0.5, "MAKE ROOM off: no room, a boost", v.plan.roomTotal, v.plan.boostTotal);
        // block sizes give the same output
        const auto o1 = play (p, head, song->mix, 0, (long) (3 * sr), 1, 1000), o2 = play (p, head, song->mix, 0, (long) (3 * sr), 333, 1000), o3 = play (p, head, song->mix, 0, (long) (3 * sr), 4096, 1000);
        check (maxDiff (o1, o2, (size_t) (2 * 0.2 * sr)) < 1e-5 && maxDiff (o2, o3, (size_t) (2 * 0.2 * sr)) < 1e-5, "blocks of 1, 333 and 4096 sound the same", maxDiff (o1, o2, 2000), maxDiff (o2, o3, 2000));
        // B: the song as it came in; DELTA: only the change
        p.setParam ("compare", 1); const auto ob = play (p, head, song->mix, 0, (long) (3 * sr), 512, 1000); p.setParam ("compare", 0);
        check (maxDiff (ob, std::vector<float> (song->mix.begin(), song->mix.begin() + (long) (6 * sr))) < 1e-6, "B: the song as it came in", maxDiff (ob, std::vector<float> (song->mix.begin(), song->mix.begin() + (long) (6 * sr))));
        p.setParam ("delta", 1); const auto od = play (p, head, song->mix, 0, (long) (3 * sr), 512, 1000); p.setParam ("delta", 0);
        double dd = 0; for (size_t i = (size_t) (2 * 0.2 * sr); i < od.size(); ++i) dd = std::max (dd, (double) std::abs (od[i] - (out[i] - song->mix[i])));
        check (dd < 1e-5, "DELTA: only the change (after the 20 ms fade-in and the 50 ms level glide)", dd);
        // solo vocals: just the vocals, at their new gain
        p.setParam ("solo3", 1); const auto os = play (p, head, song->mix, 0, (long) (3 * sr), 512, 1000); p.setParam ("solo3", 0);
        const double gv = dc::stemGain (v.plan, 3); double ds = 0; for (size_t i = (size_t) (2 * 0.2 * sr); i < os.size(); ++i) ds = std::max (ds, (double) std::abs (os[i] - gv * song->stem[3][i]));
        check (ds < 1e-5, "SOLO vocals: the vocals alone, at their new level", ds);
    }
    {   // a new plan while playing: each level glides from the old to the new over about 50 ms, sample by sample
        const long half = (long) (3 * sr); play (p, head, song->mix, 0, half, 512, 1000);
        const auto oldPlan = p.session.view().plan;
        p.setParam ("trim3", -3); settle (p);
        const auto newPlan = p.session.view().plan;
        const auto outB = play (p, head, song->mix, half, (long) sr, 512, 1000 + half);
        auto change = [&] (const dc::Plan& pl, long i) { double c = 0; for (int k = 0; k < 4; ++k) c += (dc::stemGain (pl, k) - 1) * song->stem[(size_t) k][(size_t) (2 * (half + i))]; return c; };
        double atStart = 0, atEnd = 0;
        for (long i = 0; i < 8; ++i) atStart = std::max (atStart, std::abs ((outB[(size_t) (2 * i)] - song->mix[(size_t) (2 * (half + i))]) - change (oldPlan, i)));
        for (long i = (long) (0.3 * sr); i < (long) (0.3 * sr) + 2000; ++i) atEnd = std::max (atEnd, std::abs ((outB[(size_t) (2 * i)] - song->mix[(size_t) (2 * (half + i))]) - change (newPlan, i)));
        check (atStart < 2e-3 && atEnd < 1e-4, "a new plan while playing: starts at the old levels, settles on the new ones", atStart, atEnd);
        p.setParam ("trim3", 3); settle (p);
    }
    {   // making room: the vocals need less boost, the others dip where the vocals live
        p.setParam ("room", 1); p.setParam ("roomLimit", 3); settle (p);
        const auto v = p.session.view();
        check (v.plan.roomGotDb[3] > 0.5 && v.plan.gainDb[3] < 2.6, "MAKE ROOM: room gives the vocals part of their lift, the boost shrinks", v.plan.roomGotDb[3], v.plan.gainDb[3]);
        check (std::abs (v.plan.heardDb[3] - 3.0) < 0.6, "MAKE ROOM: the vocals still come up about 3 dB where they live", v.plan.heardDb[3]);
        const auto out = play (p, head, song->mix, 0, n, 512, 1000);
        bool finite = true; for (float x : out) finite = finite && std::isfinite (x);
        check (finite, "MAKE ROOM: the output is finite");
    }
    {   // the track plays the song 5 dB quieter (a clip's gain, the channel's volume): still in sync, the stems scaled to it
        const float q5 = std::pow (10.0f, -5.0f / 20.0f);
        std::vector<float> quiet (song->mix); for (auto& v : quiet) v *= q5;
        const auto ref = play (p, head, song->mix, 0, n, 512, 1000);
        const auto out = play (p, head, quiet, 0, n, 512, 1000);
        double d = 0, e = 0; for (size_t i = (size_t) (2 * sr); i < out.size(); ++i) { const double w = q5 * ref[i]; d += (out[i] - w) * (out[i] - w); e += w * w; }
        check (p.session.inSync() && 10 * std::log10 (d / e) < -60, "the track 5 dB quieter: still in sync, the same change 5 dB down (dB off)", 10 * std::log10 (d / e), p.session.syncLevelDb());
    }
    {   // a different song on the track: DECANT steps aside
        const auto other = makeSong (sr, secs, -40, 6);
        const auto out = play (p, head, other->mix, 0, (long) (6 * sr), 512, 1000);
        check (maxDiff (out, std::vector<float> (other->mix.begin(), other->mix.begin() + (long) (12 * sr)), (size_t) (2 * 2 * sr)) < 1e-6 && ! p.session.inSync(),
               "a different song: passes through untouched (after the first moment)");
    }
    {   // jumping around the timeline and stopping
        const auto a = play (p, head, song->mix, (long) (10 * sr), (long) (2 * sr), 512, 1000 + (long long) (10 * sr));
        check (p.session.inSync(), "after a jump: in sync again");
        head.playing = false; const auto st = play (p, head, song->mix, (long) (12 * sr), (long) sr, 512, 1000 + (long long) (12 * sr)); head.playing = true;
        check (maxDiff (st, std::vector<float> (song->mix.begin() + (long) (24 * sr), song->mix.begin() + (long) (26 * sr)), 2000) < 1e-6, "stopped: passes through");
        const auto before = play (p, head, song->mix, 0, (long) sr, 512, 0);
        check (maxDiff (before, std::vector<float> (song->mix.begin(), song->mix.begin() + (long) (2 * sr)), 4096) < 1e-6, "lined up wrong (1000 samples off): steps aside within a block or two");
    }
    {   // the standalone app's player: the song from memory, whatever comes in
        DecantProcessor a; a.session.usePlayer (true); a.prepareToPlay (sr, 512);
        a.setParam ("guard", 0); a.setParam ("amount", 0); juce::MidiBuffer m; juce::Random rnd (3);
        auto run = [&] (long frames, int block, bool noise)
        {   std::vector<float> o; for (long i = 0; i < frames; i += block)
            {   juce::AudioBuffer<float> b (2, block); for (int c = 0; c < 2; ++c) for (int j = 0; j < block; ++j) b.setSample (c, j, noise ? rnd.nextFloat() * 0.2f - 0.1f : 0.0f);
                a.processBlock (b, m); for (int j = 0; j < block; ++j) { o.push_back (b.getSample (0, j)); o.push_back (b.getSample (1, j)); } } return o; };
        auto peak = [] (const std::vector<float>& v, size_t from = 0) { double x = 0; for (size_t i = from; i < v.size(); ++i) x = std::max (x, (double) std::abs (v[i])); return x; };
        auto step = [] (const std::vector<float>& v) { double x = 0; for (size_t i = 2; i < v.size(); ++i) x = std::max (x, (double) std::abs (v[i] - v[i - 2])); return x; };
        check (peak (run (4096, 512, true)) > 0.05, "PLAYER, no song: the input is heard");
        a.session.adoptSong (song, 0, "Player"); pump (200); settle (a);
        check (peak (run (4096, 512, true)) == 0.0, "PLAYER stopped: silence, the input is not heard");
        a.session.play (true); const auto o = run ((long) (2 * sr), 512, true);
        const size_t f = (size_t) (2 * 0.05 * sr); double d = 0; for (size_t i = f; i < o.size(); ++i) d = std::max (d, (double) std::abs (o[i] - song->mix[i]));
        check (d < 1e-5 && a.session.inSync() && a.session.playing(), "PLAYER playing, nothing changed: the song exactly", d);
        a.session.seek (10.0); const auto j = run ((long) sr, 480, true); const long at = (long) std::llround (10 * sr); double best = 1e9;
        for (long lag = 0; lag <= 1440; lag += 480) { double e = 0; for (long i = (long) (0.3 * sr); i < (long) (0.6 * sr); ++i) e = std::max (e, (double) std::abs (j[(size_t) (2 * i)] - song->mix[(size_t) (2 * (at + i - lag))])); best = std::min (best, e); }
        check (best < 1e-5, "PLAYER jumps to 10 s", best, a.session.playheadSeconds());
        double songStep = 0; for (size_t i = 2; i < song->mix.size(); ++i) songStep = std::max (songStep, (double) std::abs (song->mix[i] - song->mix[i - 2]));
        a.session.play (false); auto e = run (8192, 64, true); auto all = j; all.insert (all.end(), e.begin(), e.end());
        check (peak (e, 4096) == 0.0 && step (all) <= songStep * 1.05 + 1e-4, "PLAYER jump and stop: no click, then silence", step (all), songStep);
        const float held = a.session.playheadSeconds(); run (4096, 512, true); check (std::abs (a.session.playheadSeconds() - held) < 1e-4, "PLAYER stopped: it stays where it is", held);
        a.setParam ("amount", 100); a.setParam ("target", 1); a.setParam ("room", 0); a.setParam ("eq", 0); a.setParam ("trim3", 3); settle (a);
        a.session.seek (0); a.session.play (true); const auto c = run (n - (n % 512), 512, false); const auto g = landed (*song, c, (long) sr, n - 3 * (long) sr);
        check (g[3] - g[0] > 2.7, "PLAYER: the new balance is heard (vocals +3)", g[3] - g[0]);
        run (4096, 512, false); check (! a.session.playing() && a.session.playheadSeconds() < 0.01f, "PLAYER at the end: stops, back at the start", a.session.playheadSeconds());
        a.session.play (true); run ((long) sr, 512, false); a.session.seek (1e6); run ((long) sr / 4, 512, false); check (a.session.playheadSeconds() < 2.0f, "PLAYER: a jump past the end starts over", a.session.playheadSeconds());
        juce::MemoryBlock mb; a.getStateInformation (mb);
        DecantProcessor plain; check (! plain.session.hasPlayer(), "in a DAW there is no player");
    }
    {   // a project saved with a decanted song and opened again: the stems come back (state set before and after the host prepares)
        DecantProcessor a; Head ha; a.setPlayHead (&ha); a.prepareToPlay (sr, 512);
        a.session.adoptSong (song, 1000, "Saved song", true); pump (300);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        for (int order = 0; order < 2; ++order)
        {   DecantProcessor b; Head hb; b.setPlayHead (&hb);
            if (order == 0) { b.setStateInformation (mb.getData(), (int) mb.getSize()); b.prepareToPlay (sr, 512); }
            else { b.prepareToPlay (sr, 512); b.setStateInformation (mb.getData(), (int) mb.getSize()); }
            for (int i = 0; i < 100 && ! b.session.view().hasSong; ++i) pump (100);
            const auto v = b.session.view();
            check (v.hasSong && v.songName == "Saved song" && b.session.lineUp() == 1000, order == 0 ? "project reopened (state, then prepare): the decanted stems come back, lined up" : "project reopened (prepare, then state): the decanted stems come back, lined up",
                   v.hasSong ? 1.0 : 0.0, (double) b.session.lineUp()); }
        if (std::getenv ("DECANT_DEBUG_STATE"))
        {   juce::String xml; if (auto x = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())) xml = x->toString();
            std::printf ("     saved state: %s\n", xml.fromFirstOccurrenceOf ("<SESSION", true, false).replace ("\n", " ").toRawUTF8());
            DecantProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); b.prepareToPlay (sr, 512); pump (3000);
            std::printf ("     status: %s / stage %d\n", b.session.view().status.toRawUTF8(), (int) b.session.view().stage);
            std::exit (0); }
    }
    {   // saved and opened again: the settings come back
        juce::MemoryBlock mb; p.getStateInformation (mb);
        DecantProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.param ("trim3") - 3.0f) < 1e-4 && q.param ("room") > 0.5f && q.param ("target") > 0.5f, "state: the settings come back", q.param ("trim3"));
    }
    {   // a reference: the target is the reference's balance
        auto ref = makeSong (sr, 12, 4, -3); dc::Analysis a; a.run (*ref);
        p.session.adoptReference (a.now, dc::tonalBalance (a), "ref"); p.setParam ("target", 0);
        for (int k = 0; k < 4; ++k) p.setParam (DecantProcessor::stemId ("trim", k), 0);
        p.setParam ("room", 0); p.setParam ("range", 6); settle (p);
        const auto out = play (p, head, song->mix, 0, n, 512, 1000);
        const auto g = landed (*song, out, (long) sr, n - 2 * (long) sr);
        check (std::abs ((g[3] - g[0]) - 4.0) < 0.6 && std::abs ((g[1] - g[0]) + 3.0) < 0.6, "REFERENCE: vocals +4, bass -3 like the reference", g[3] - g[0], g[1] - g[0]);
    }
    {   // a style: stems outside the style's range move to its nearer edge, stems inside stay
        p.setParam ("target", 2); p.setParam ("room", 0);
        for (int sIx : { 2, 4 })
        {   p.setParam ("style", (float) sIx); settle (p);
            const auto v = p.session.view(); const auto& sty = dc::kStyles[sIx]; double worst = 0;
            for (int k = 0; k < 4; ++k)
            {   const double want = (sty.free[k] || v.now.rel[k] <= -20) ? v.now.rel[k] : std::clamp (v.now.rel[k], sty.lo[k], sty.hi[k]);
                worst = std::max (worst, std::abs (v.plan.target.rel[k] - want)); }
            char what[96]; std::snprintf (what, sizeof (what), "STYLE %s: each stem aimed at its range (inside stays, outside to the edge)", sty.name);
            check (worst < 0.05, what, worst); }
    }
    {   // BY SECTION: a song whose vocals drop 12 dB halfway, aimed at a reference with the first half's balance
        const auto A = makeSong (sr, 40, 0), Bq = makeSong (sr, 40, -12);
        auto S = std::make_shared<dc::Song>(); S->sr = sr; S->n = A->n; S->mix = A->mix; S->stem = A->stem;
        const long half = (long) (20 * sr);
        for (long i = 2 * half; i < 2 * S->n; ++i) { S->mix[(size_t) i] = Bq->mix[(size_t) i]; for (int k = 0; k < 4; ++k) S->stem[(size_t) k][(size_t) i] = Bq->stem[(size_t) k][(size_t) i]; }
        dc::Analysis ra; ra.run (*A);
        DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); q.setParam ("guard", 0);
        q.session.adoptSong (S, 0, "Two halves"); pump (200);
        q.session.adoptReference (ra.now, dc::tonalBalance (ra), "First half");
        q.setParam ("target", 0); q.setParam ("amount", 100); q.setParam ("range", 12); q.setParam ("room", 0); q.setParam ("eq", 0); q.setParam ("sections", 1);
        settle (q);
        const auto v = q.session.view(); const auto& secs = v.plan.sections;
        check (secs.size() >= 2, "BY SECTION: the change halfway starts a new section", (double) secs.size());
        if (secs.size() >= 2)
        {   const auto& a = secs.front(); const auto& b = secs.back();
            double worst = 0; for (const auto& sc : secs) for (int k = 0; k < 4; ++k) worst = std::max (worst, std::abs (sc.gainDb[(size_t) k] - v.plan.gainDb[(size_t) k]));
            check (worst <= 3.0 + 1e-6, "BY SECTION: no section moves more than 3 dB from the song's gains", worst);
            check (b.gainDb[3] - a.gainDb[3] > 2.0, "BY SECTION: the quiet-vocal half gets the vocals lifted more", a.gainDb[3], b.gainDb[3]);
            const double atBoundary = (double) b.start / sr; check (std::abs (atBoundary - 20.0) < 2.0, "BY SECTION: the section starts near the change (20 s)", atBoundary); }
        const auto out = play (q, hq, S->mix, 0, S->n, 512, 0);
        const auto g1 = landed (*S, out, (long) (6 * sr), (long) (8 * sr)), g2 = landed (*S, out, (long) (26 * sr), (long) (8 * sr));
        check ((g2[3] - g2[0]) - (g1[3] - g1[0]) > 2.0, "BY SECTION: heard in the output, the vocals come up more in the second half", g1[3] - g1[0], g2[3] - g2[0]);
        double jump = 0; for (long i = (long) (18 * sr); i < (long) (22 * sr); ++i) { const double d0 = out[(size_t) (2 * i)] - S->mix[(size_t) (2 * i)], d1 = out[(size_t) (2 * i + 2)] - S->mix[(size_t) (2 * i + 2)]; jump = std::max (jump, std::abs (d1 - d0)); }
        double typ = 0; for (long i = (long) (10 * sr); i < (long) (14 * sr); ++i) { const double d0 = out[(size_t) (2 * i)] - S->mix[(size_t) (2 * i)], d1 = out[(size_t) (2 * i + 2)] - S->mix[(size_t) (2 * i + 2)]; typ = std::max (typ, std::abs (d1 - d0)); }
        double typ2 = 0; for (long i = (long) (26 * sr); i < (long) (30 * sr); ++i) { const double d0 = out[(size_t) (2 * i)] - S->mix[(size_t) (2 * i)], d1 = out[(size_t) (2 * i + 2)] - S->mix[(size_t) (2 * i + 2)]; typ2 = std::max (typ2, std::abs (d1 - d0)); }
        typ = std::max (typ, typ2);                                    // (the busier of the two sections either side)
        check (jump < 2.0 * typ + 1e-3, "BY SECTION: no click where the sections meet (the change moves no faster than elsewhere)", jump, typ);
        {   // by hand: lines where the user puts them (to the sample), and one section given another's balance
            const long l1 = (long) (12.345 * sr), l2 = (long) (27.5 * sr);
            std::vector<dc::Settings::Copy> cp (3); cp[2].set = true; cp[2].gainDb = secs.front().gainDb; cp[2].levelDb = secs.front().levelDb;
            q.session.setSections ({ l2, l1 }, cp); settle (q);
            const auto& hs = q.session.view().plan.sections;
            check (hs.size() == 3 && hs[1].start == l1 && hs[2].start == l2, "BY SECTION by hand: the sections start exactly at the lines put there (s)", hs.size() > 1 ? hs[1].start / sr : 0.0, hs.size() > 2 ? hs[2].start / sr : 0.0);
            check (hs.size() == 3 && hs[2].copied && std::abs (hs[2].gainDb[3] - secs.front().gainDb[3]) < 1e-9 && ! hs[1].copied, "BY SECTION by hand: ctrl + drag copies a section's balance onto another", hs.size() == 3 ? hs[2].gainDb[3] : 0.0);
            {   // a section picked and trimmed on its own: only that section moves, by the trim
                const auto before = q.session.view().plan.sections; auto cp2 = cp; cp2[1].trimDb[3] = 4.0;
                q.session.setSections ({ l1, l2 }, cp2); settle (q);
                const auto& after = q.session.view().plan.sections;
                const bool same0 = after.size() == 3 && std::abs (after[0].gainDb[3] - before[0].gainDb[3]) < 1e-6;
                check (same0 && std::abs (after[1].gainDb[3] - before[1].gainDb[3] - 4.0) < 1e-6 && std::abs (after[1].target.rel[3] - before[1].target.rel[3] - 4.0) < 1e-6,
                       "BY SECTION: a picked section's own trim moves that section only (vocals dB, its target LU)", after.size() == 3 ? after[1].gainDb[3] - before[1].gainDb[3] : 0.0, after.size() == 3 ? after[1].target.rel[3] - before[1].target.rel[3] : 0.0);
                cp = cp2; }
            {   // in playback each section's settings hold up to its line, and the next one's come in right after it
                const auto pl = q.session.view().plan; const auto o = play (q, hq, S->mix, 0, S->n, 512, 0);
                auto off = [&] (long from, long to, const dc::Plan::Section& s)
                {   double d = 0; for (long i = from; i < to; ++i) { double w = S->mix[(size_t) (2 * i)]; for (int k = 0; k < 4; ++k) w += (dc::dbToGain (s.gainDb[(size_t) k] + s.levelDb) - 1) * S->stem[(size_t) k][(size_t) (2 * i)]; d = std::max (d, std::abs (o[(size_t) (2 * i)] - w)); } return d; };
                const double before = off (l1 - (long) (0.5 * sr), l1, pl.sections[0]), after = off (l1 + (long) (0.25 * sr), l1 + (long) (2 * sr), pl.sections[1]), wrong = off (l1 + (long) (0.25 * sr), l1 + (long) (2 * sr), pl.sections[0]);
                check (before < 1e-3 && after < 1e-3 && wrong > 0.02, "BY SECTION in playback: the first section's levels to its last sample, the next one's within 0.25 s of the line (peak error)", before, after); }
            {   // a section's own AMOUNT and RANGE: that section only
                const auto before = q.session.view().plan.sections; auto cp3 = cp; cp3[1].amount = 0.0; cp3[1].trimDb = {};
                q.session.setSections ({ l1, l2 }, cp3); settle (q); auto a = q.session.view().plan.sections;
                double w1 = 0; for (int k = 0; k < 4; ++k) w1 = std::max (w1, std::abs (a[1].gainDb[(size_t) k]));
                check (w1 < 0.05 && std::abs (a[0].gainDb[3] - before[0].gainDb[3]) < 1e-6 && a[1].own && ! a[0].own, "BY SECTION: a section's own AMOUNT at 0 leaves that section as it is, the first one stays put (dB)", w1, a[0].gainDb[3] - before[0].gainDb[3]);
                cp3[2].set = false; cp3[2].amount = 1.0; cp3[2].rangeDb = 2.0; q.session.setSections ({ l1, l2 }, cp3); settle (q); a = q.session.view().plan.sections;
                double w2 = 0; for (int k = 0; k < 4; ++k) w2 = std::max (w2, std::abs (a[2].gainDb[(size_t) k]));
                check (w2 <= 2.0 + 1e-6 && w2 > 1.5, "BY SECTION: a section's own RANGE of 2 dB holds its gains to 2 dB", w2);
                juce::MemoryBlock m2; q.getStateInformation (m2); DecantProcessor r2; r2.setStateInformation (m2.getData(), (int) m2.getSize()); pump (200);
                const auto c = r2.session.sectionCopies(); check (c.size() == 3 && std::abs (c[1].amount) < 1e-6 && std::abs (c[2].rangeDb - 2) < 1e-6 && c[0].amount < 0, "BY SECTION: a section's own AMOUNT and RANGE are saved with the project");
                q.session.setSections ({ l1, l2 }, cp); settle (q); }
            {   // the window goes along: each line crossed, it shows that section; a click holds until the next line; the whole song stays
                std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor()); auto& ui = dynamic_cast<DecantEditor*> (ed.get())->ui();
                auto at = [&] (double s) { play (q, hq, S->mix, (long) (s * sr), 4096, 512, (long long) (s * sr)); ui.pullNow(); return ui.shownSection(); };
                const int a = at (2), b = at (13), c = at (30); ui.selectSection (0); const int held = at (31), next = at (3), then = at (14); ui.selectSection (-1); const int w1 = at (30), w2 = at (2);
                check (a == 0 && b == 1 && c == 2, "BY SECTION: the window shows the section that plays, line by line", b, c);
                check (held == 0 && next == 0 && then == 1, "BY SECTION: a clicked section shows until the next line is crossed", held, then);
                check (w1 == -1 && w2 == -1, "BY SECTION: WHOLE SONG stays while it plays", w1, w2); }
            juce::MemoryBlock mb; q.getStateInformation (mb); DecantProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize()); pump (300);
            check (r.session.sectionsByHand() && r.session.sectionCopies().size() == 3 && r.session.sectionCopies()[2].set && std::abs (r.session.sectionCopies()[1].trimDb[3] - 4.0) < 1e-3,
                   "BY SECTION by hand: the lines, copies and section trims are saved with the project");
            q.session.autoSections(); settle (q);
            check (! q.session.sectionsByHand() && q.session.view().plan.sections.size() == secs.size(), "BY SECTION: AUTO puts DECANT's own lines back", (double) q.session.view().plan.sections.size()); }
        q.setParam ("sections", 0); settle (q);
        check (q.session.view().plan.sections.empty(), "BY SECTION off: one balance for the song");
    }
    {   // PEAK GUARD in ACCURATE: a big EQ lift on the drums stays under the song's peaks; turned down, never up
        DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512);
        q.session.adoptSong (song, 0, "Test song"); pump (200);
        q.setParam ("amount", 0); for (int k = 0; k < 4; ++k) q.setParam (DecantProcessor::stemId ("trim", k), 0);
        q.setParam (DecantProcessor::eqId (0, "g", 0), 12); settle (q);
        auto peak = [&] (const std::vector<float>& o, long from, long to) { float pk = 0; for (long i = from; i < to; ++i) for (int c = 0; c < 2; ++c) pk = std::max (pk, std::abs (o[(size_t) (2 * i + c)])); return pk; };
        q.setParam ("guard", 0); const auto o0 = play (q, hq, song->mix, 0, n, 512, 0);
        q.setParam ("guard", 1); const auto o1 = play (q, hq, song->mix, 0, n, 512, 0);
        const float pin = peak (song->mix, n / 4, n), p0 = peak (o0, n / 4, n), p1 = peak (o1, n / 4, n);
        check (p0 > 1.05f * pin && p1 <= 1.01f * pin, "PEAK GUARD: a +12 dB low shelf on the drums no higher than the song's peaks (dB over them: off, on)", 20 * std::log10 (p0 / pin), 20 * std::log10 (p1 / pin));
        q.setParam (DecantProcessor::eqId (0, "g", 0), -12); settle (q); play (q, hq, song->mix, 0, n, 512, 0);
        check (q.session.matchDb() <= 1e-4f, "PEAK GUARD: never turns up (a cut leaves it at 0 dB or below)", q.session.matchDb());
    }
    {   // STEM EQ: the user's own EQ on one stem changes that stem only; off, the song is as it was
        dc::UserEq e; e.band[2] = { 1000, 6, 1.0 };
        check (std::abs (dc::userResponseDb (e, 1000) - 6) < 0.05 && std::abs (dc::userResponseDb (e, 60)) < 0.1, "STEM EQ: a +6 dB bell is +6 dB at its centre, flat far away", dc::userResponseDb (e, 1000), dc::userResponseDb (e, 60));
        DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); q.setParam ("guard", 0);
        q.session.adoptSong (song, 0, "Test song"); pump (200);
        q.setParam ("target", 1); q.setParam ("amount", 0); q.setParam ("room", 0); q.setParam ("eq", 0); settle (q);
        const auto plain = play (q, hq, song->mix, 0, n, 512, 0);
        const auto g0 = landed (*song, plain, (long) (2 * sr), (long) (8 * sr));
        q.setParam (DecantProcessor::eqId (3, "g", 2), 9); q.setParam (DecantProcessor::eqId (3, "f", 2), 1100); q.setParam (DecantProcessor::eqId (3, "q", 2), 1.0f);
        const auto eqd = play (q, hq, song->mix, 0, n, 512, 0);
        const auto g1 = landed (*song, eqd, (long) (2 * sr), (long) (8 * sr));
        double others = 0; for (int k = 0; k < 3; ++k) others = std::max (others, std::abs (g1[(size_t) k] - g0[(size_t) k]));
        check (g1[3] - g0[3] > 2.0 && others < 0.1, "STEM EQ: a vocal bell at the voice's upper partial lifts the vocals, the other stems stay put", g1[3] - g0[3], others);
        q.setParam (DecantProcessor::eqId (3, "enabled"), 0);
        play (q, hq, song->mix, 0, (long) sr, 512, 0);                 // (the glide back to flat)
        const auto off = play (q, hq, song->mix, 0, n, 512, 0);
        check (maxDiff (off, plain) < 1e-6, "STEM EQ off: the output is exactly what it was without it", maxDiff (off, plain));
    }
    {   // the stem outputs: each stem as processed on its own pair; together they are the main output
        DecantProcessor q; Head hq; q.setPlayHead (&hq); q.enableAllBuses(); q.prepareToPlay (sr, 512);
        check (q.getTotalNumOutputChannels() == 10, "STEM OUTPUTS: main + four stereo stem outputs", q.getTotalNumOutputChannels());
        q.session.adoptSong (song, 0, "Test song"); pump (200);
        q.setParam ("target", 1); q.setParam ("amount", 100); q.setParam ("room", 0); q.setParam (DecantProcessor::stemId ("trim", 3), 3); settle (q);
        juce::MidiBuffer m; double worst = 0, vocal = 0, mutedV = 0; const int b = 512;
        for (long i = 0; i < (long) (6 * sr); i += b)
        {   juce::AudioBuffer<float> buf (10, b); buf.clear();
            for (int j = 0; j < b; ++j) { buf.setSample (0, j, song->mix[(size_t) (2 * (i + j))]); buf.setSample (1, j, song->mix[(size_t) (2 * (i + j) + 1)]); }
            hq.pos = i; q.processBlock (buf, m);
            if (i < (long) (0.5 * sr)) continue;
            for (int j = 0; j < b; ++j) for (int c = 0; c < 2; ++c)
            {   double sum = 0; for (int k = 0; k < 4; ++k) sum += buf.getSample (2 + 2 * k + c, j);
                worst = std::max (worst, std::abs (sum - buf.getSample (c, j))); vocal = std::max (vocal, (double) std::abs (buf.getSample (8 + c, j))); } }
        check (worst < 1e-5 && vocal > 0.05, "STEM OUTPUTS: the four stems add up to the main output", worst, vocal);
        q.setParam (DecantProcessor::stemId ("mute", 3), 1);
        for (long i = (long) (6 * sr); i < (long) (7 * sr); i += b)
        {   juce::AudioBuffer<float> buf (10, b); buf.clear();
            for (int j = 0; j < b; ++j) { buf.setSample (0, j, song->mix[(size_t) (2 * (i + j))]); buf.setSample (1, j, song->mix[(size_t) (2 * (i + j) + 1)]); }
            hq.pos = i; q.processBlock (buf, m);
            for (int j = 0; j < b; ++j) mutedV = std::max (mutedV, (double) std::abs (buf.getSample (8, j))); }
        check (mutedV == 0.0, "STEM OUTPUTS: a muted stem's output is silent", mutedV);
    }
    {   // MODELS that come with the download: inside DECANT.vst3/Contents/Resources/Models, here beside the test program
        const auto bundled = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile ("DECANT.vst3/Contents/Resources/Models");
        if (bundled.getChildFile ("ggml-model-htdemucs_ft_vocals-4s-f16.bin").existsAsFile())
        {   juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
            { juce::PropertiesFile ps (o); for (const char* k : { "model", "model4", "modelFt", "liveModel", "modelPick" }) ps.removeValue (k); ps.saveIfNeeded(); }
            const auto f = dc::Session::findModels();
            check (f.four.getParentDirectory() == bundled && f.fine.getParentDirectory() == bundled && f.live.getParentDirectory() == bundled,
                   "MODELS: the ones that come with the plug-in are found in its own bundle (4-source, fine-tuned, light)");
            dc::Separator sep; std::string err; const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const bool ok = sep.load (f.fine.getFullPathName().toStdString(), err);
            std::printf ("     fine-tuned: %s\n", ok ? "loaded" : err.c_str());
            check (ok, "MODELS: FINE-TUNED's four files load (s)", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
            { juce::PropertiesFile ps (o); for (const char* k : { "model", "model4", "modelFt", "liveModel", "modelPick" }) ps.removeValue (k); ps.saveIfNeeded(); }
        }
        else std::printf ("skip the bundled-models check (no DECANT.vst3 with models beside the test)\n");
    }
    {   // the whole unzipped download in the VST3 folder, however it was put there. (With HOME an empty folder: DECANT_FIND_TEST=1)
        if (juce::SystemStats::getEnvironmentVariable ("DECANT_FIND_TEST", {}) == "1")
        {   const std::string up = "/mnt/user-data/uploads/"; const auto v = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3");
            for (const char* where : { "DECANT.vst3/Contents/Resources/Models", "DECANT/DECANT.vst3/Contents/Resources/Models", "DECANT-Windows/DECANT/DECANT.vst3/Contents/Resources/Models", "Noise Division Suite/DECANT/DECANT.vst3/Contents/Resources/Models", "Models", "" })
            {   v.deleteRecursively(); const auto d = juce::String (where).isEmpty() ? v : v.getChildFile (where); d.createDirectory(); const auto other = v.getChildFile ("Other.vst3/Contents/Resources/Models"); other.createDirectory();
                for (const char* n : { "ggml-model-htdemucs-4s-f16.bin", "drums-9619578f.pth", "bass-8d85a5bd.pth", "other-b52fbbf7.pth", "vocals-b62c91ce.pth" }) { juce::File (up + n).createSymbolicLink (d.getChildFile (n), false); juce::File (up + n).createSymbolicLink (other.getChildFile (n), false); }
                const auto t0 = juce::Time::getMillisecondCounterHiRes(); const auto f = dc::Session::findModels(); const auto label = "MODELS: found in the VST3 folder, put there as \"" + juce::String (where) + "\" (ms)";
                check (f.four.getParentDirectory() == d && f.live.getParentDirectory() == d, label.toRawUTF8(), juce::Time::getMillisecondCounterHiRes() - t0); }
            v.deleteRecursively(); check (! dc::Session::findModels().four.existsAsFile(), "MODELS: none there, none found"); return fails != 0; }
    }
    {   // the models found by themselves: the files put in DECANT's Models folder (here as links to the uploads)
        const auto dir = dc::Session::modelsFolder(); const std::string up = "/mnt/user-data/uploads/";
        juce::StringArray made;
        for (const char* n : { "ggml-model-htdemucs-4s-f16.bin", "drums-9619578f.pth", "bass-8d85a5bd.pth", "other-b52fbbf7.pth", "vocals-b62c91ce.pth" })
            if (juce::File (up + n).existsAsFile() && ! dir.getChildFile (n).exists()) { juce::File (up + n).createSymbolicLink (dir.getChildFile (n), false); made.add (n); }
        const bool bundledHere = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile ("DECANT.vst3/Contents/Resources/Models").isDirectory();
        if (made.size() == 5 && ! bundledHere)                      // (with models in a bundle beside the test, those come first)
        {
            // as on a new computer: nothing remembered
            juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
            { juce::PropertiesFile ps (o); for (const char* k : { "model", "model4", "modelFt", "liveModel", "modelPick" }) ps.removeValue (k); ps.saveIfNeeded(); }
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); const auto f = dc::Session::findModels(); const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            check (f.four.getParentDirectory() == dir && f.live.existsAsFile() && ! f.fine.existsAsFile(), "MODELS: found by themselves in the Models folder (4-source and the live model; no fine-tuned here), in ms", ms);
            DecantProcessor q; q.prepareToPlay (sr, 512);
            for (int i = 0; i < 100 && (q.session.view().lookingForModels || ! q.session.view().haveFour); ++i) pump (50);
            auto v = q.session.view();
            check (v.haveFour && v.haveModel && v.modelPick == 0 && ! v.haveFine && v.haveLiveFiles && ! v.haveLiveModel, "MODELS: a new DECANT uses the 4-source one; the light model waits until LIVE is switched on");
            q.setParam ("live", 1); for (int i = 0; i < 200 && ! q.session.view().haveLiveModel; ++i) pump (50);
            pump (300);
            check (q.session.view().haveLiveModel && q.getLatencySamples() > 0, "MODELS: LIVE switched on takes the light model by itself", (double) q.getLatencySamples());
            DecantProcessor q2; q2.prepareToPlay (sr, 512); const auto t1 = juce::Time::getMillisecondCounterHiRes(); q2.setParam ("live", 1);
            for (int i = 0; i < 200 && ! q2.session.view().haveLiveModel; ++i) pump (20);
            check (q2.session.view().haveLiveModel, "MODELS: a second DECANT shares the loaded light model (ms to be ready)", juce::Time::getMillisecondCounterHiRes() - t1);
        }
        else std::printf ("skip MODELS checks (the model files aren't here)\n");
        for (const auto& n : made) dir.getChildFile (n).deleteFile();
    }
    {   // LIVE: separated as it plays (the live model's four files), with a fixed delay the host is told about
        const std::string up = "/mnt/user-data/uploads/";
        auto m = std::make_shared<dc::live::Model>(); std::string err;
        if (! m->load ({ up + "drums-9619578f.pth", up + "bass-8d85a5bd.pth", up + "other-b52fbbf7.pth", up + "vocals-b62c91ce.pth" }, err))
            std::printf ("skip LIVE checks (no live model here: %s)\n", err.c_str());
        else
        {
            // a real piece of music with vocals if there is one (raw stereo floats at 44.1 kHz), else the made-up song
            std::vector<float> x; { juce::File f ("/tmp/live/in200.f32"); juce::MemoryBlock mb; if (f.loadFileAsData (mb)) { x.resize (mb.getSize() / 4); std::memcpy (x.data(), mb.getData(), x.size() * 4); } }
            if (x.size() < (size_t) (2 * 24 * sr)) x = song->mix; else x.resize ((size_t) (2 * 24 * sr));
            const long N = (long) x.size() / 2;
            DecantProcessor q; Head hq; q.setPlayHead (&hq);
            q.setParam ("live", 1); q.setParam ("target", 1); q.setParam ("amount", 100); q.setParam ("guard", 0);
            for (int k = 0; k < 4; ++k) { q.setParam (DecantProcessor::stemId ("trim", k), 0); q.setParam (DecantProcessor::stemId ("gain", k), 0); }
            q.session.settingsChanged (q.settingsNow(), q.useReference());
            q.session.adoptLiveModel (m);
            q.prepareToPlay (sr, 512);
            const long L = q.getLatencySamples();
            check (L > 0.3 * sr && L < 0.6 * sr, "LIVE: the host is told the delay, under 0.6 s (seconds)", L / sr);
            // played in real time, as a host would (the work runs beside the audio)
            std::vector<float> out ((size_t) (2 * N)); juce::MidiBuffer mid; const auto t0 = std::chrono::steady_clock::now();
            const long half = N / 2; std::array<double, 4> gainsA {};
            for (long i = 0; i < N; i += 512)
            {
                if (i == (half / 512) * 512)                              // halfway: the vocals' fader 3 dB up
                {   gainsA = q.session.view().liveGainDb; q.setParam (DecantProcessor::stemId ("gain", 3), 3); }
                const int b = (int) std::min (512L, N - i); juce::AudioBuffer<float> buf (2, b);
                for (int j = 0; j < b; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                hq.pos = i; q.processBlock (buf, mid);
                for (int j = 0; j < b; ++j) { out[(size_t) (2 * (i + j))] = buf.getSample (0, j); out[(size_t) (2 * (i + j) + 1)] = buf.getSample (1, j); }
                std::this_thread::sleep_until (t0 + std::chrono::duration<double> ((i + b) / sr));
            }
            const auto v = q.session.view();
            const long at = (half / 512) * 512;
            double e = 0, d = 0;                                     // first half: no change asked, so the delayed song exactly
            for (long i = L; i < at; ++i) for (int c = 0; c < 2; ++c) { const double a = out[(size_t) (2 * i + c)], r = x[(size_t) (2 * (i - L) + c)]; e += r * r; d += (a - r) * (a - r); }
            check (10 * std::log10 ((d + 1e-30) / (e + 1e-30)) < -90, "LIVE: no change asked, the output is the song, delayed exactly by what the host was told (dB)", 10 * std::log10 ((d + 1e-30) / (e + 1e-30)));
            check (std::abs (gainsA[0]) < 0.01 && std::abs (gainsA[3]) < 0.01, "LIVE: target OFF keeps every stem at 0 dB", gainsA[0], gainsA[3]);
            // the fader is heard at once: the change, from the block it moved in, against what +3 dB on the model's own vocals would add
            std::vector<float> whole; dc::live::Stream::whole (*m, x.data(), N, sr, whole);
            auto changeVs = [&] (long from, long to)
            {   double ew = 0, ed = 0, ec = 0;
                for (long i = from; i < to; ++i) for (int c = 0; c < 2; ++c)
                {   const double ch = out[(size_t) (2 * i + c)] - x[(size_t) (2 * (i - L) + c)], want = (std::pow (10.0, 3.0 / 20) - 1) * whole[(size_t) ((i - L) * 8 + 6 + c)];
                    ew += want * want; ed += (ch - want) * (ch - want); ec += ch * ch; }
                return std::array<double, 2> { 10 * std::log10 ((ew + 1e-30) / (ed + 1e-30)), 10 * std::log10 ((ec + 1e-30) / (ew + 1e-30)) }; };
            const auto soon = changeVs (at + (long) (0.03 * sr), at + (long) (0.1 * sr)), later = changeVs (at + (long) (0.1 * sr), N);
            check (soon[1] > -1.5 && soon[1] < 1.5, "LIVE: the fader is heard within 30 ms of moving it, not a delay later (level of the change against +3 dB of vocals, dB)", soon[1]);
            check (later[0] > 8 && std::abs (later[1]) < 1.0, "LIVE: +3 dB on the vocals' fader adds what +3 dB of the model's vocals would (match dB, level dB)", later[0], later[1]);
            check (v.liveMisses == 0, "LIVE: kept up with the music (never passed through)", (double) v.liveMisses, v.liveLoad);
            std::printf ("     LIVE balance heard (LU against the song): drums %.1f, bass %.1f, other %.1f, vocals %.1f; work %.0f%% of real time\n",
                         v.liveNow.rel[0], v.liveNow.rel[1], v.liveNow.rel[2], v.liveNow.rel[3], 100.0 * v.liveLoad);
            // plays x again from the start (real time), with the timeline going on; returns what came out
            long long tl = N; const auto t1 = std::chrono::steady_clock::now();
            auto again = [&] (long len)
            {   std::vector<float> o ((size_t) (2 * len));
                for (long i = 0; i < len; i += 512)
                {   const int b = (int) std::min (512L, len - i); juce::AudioBuffer<float> buf (2, b);
                    for (int j = 0; j < b; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                    hq.pos = tl + i; q.processBlock (buf, mid);
                    for (int j = 0; j < b; ++j) { o[(size_t) (2 * (i + j))] = buf.getSample (0, j); o[(size_t) (2 * (i + j) + 1)] = buf.getSample (1, j); }
                    std::this_thread::sleep_until (t1 + std::chrono::duration<double> ((tl - N + i + b) / sr)); }
                tl += len; return o; };
            {   // no target in LIVE: STYLE (or a reference) changes nothing there
                q.setParam ("target", 2); q.setParam (DecantProcessor::stemId ("gain", 3), 0); q.session.settingsChanged (q.settingsNow(), q.useReference());
                const auto o = again (N); double e2 = 0, d2 = 0;
                for (long i = L + (long) sr; i < N; ++i) for (int c = 0; c < 2; ++c) { const double a2 = o[(size_t) (2 * i + c)], r = x[(size_t) (2 * (i - L) + c)]; e2 += r * r; d2 += (a2 - r) * (a2 - r); }
                check (10 * std::log10 ((d2 + 1e-30) / (e2 + 1e-30)) < -90, "LIVE: no target balance (STYLE picked, faders at 0: the song as it was, dB)", 10 * std::log10 ((d2 + 1e-30) / (e2 + 1e-30)));
                q.setParam ("target", 1); }
            {   // DELTA on the focus: only what the vocals' fader adds
                q.setParam (DecantProcessor::stemId ("gain", 3), 6); q.setParam ("focus", 3); q.setParam ("fdelta", 1);
                const auto o = again ((long) (8 * sr)); double ew = 0, ed = 0;
                for (long i = L + (long) sr; i < (long) (8 * sr); ++i) for (int c = 0; c < 2; ++c)
                {   const double want = (std::pow (10.0, 6.0 / 20) - 1) * whole[(size_t) ((i - L) * 8 + 6 + c)]; ew += want * want; ed += (o[(size_t) (2 * i + c)] - want) * (o[(size_t) (2 * i + c)] - want); }
                check (10 * std::log10 ((ew + 1e-30) / (ed + 1e-30)) > 8, "LIVE DELTA on the focus: only what +6 dB on the vocals adds (match dB)", 10 * std::log10 ((ew + 1e-30) / (ed + 1e-30)));
                q.setParam ("fdelta", 0); }
            {   // PEAK GUARD: the vocals 6 dB up stay under the song's own peaks; a cut is left as it is (never turned up)
                auto peak = [&] (const std::vector<float>& o, long from, long to, long shift) { float pk = 0; for (long i = from; i < to; ++i) for (int c = 0; c < 2; ++c) pk = std::max (pk, std::abs (o[(size_t) (2 * (i - shift) + c)])); return pk; };
                q.setParam ("guard", 0); const auto o0 = again (N);
                q.setParam ("guard", 1); const auto o1 = again (N);
                const long from = N / 2, to = N; const float pin = peak (x, from - L, to - L, 0), p0 = peak (o0, from, to, 0), p1 = peak (o1, from, to, 0);
                check (p0 > 1.05f * pin && p1 <= 1.01f * pin, "LIVE PEAK GUARD: +6 dB on the vocals no higher than the song's peaks (dB over them: off, on)", 20 * std::log10 (p0 / pin), 20 * std::log10 (p1 / pin));
                {   // DELTA held, then let go: the guard holds its level while only the change plays, so nothing jumps up after
                    const float before = q.session.matchDb();
                    q.setParam ("delta", 1); again ((long) (3 * sr)); const float during = q.session.matchDb(); q.setParam ("delta", 0); again (512);
                    check (before < -0.1f && std::abs (during - before) < 1e-4f && q.session.matchDb() <= before + 0.01f,
                           "LIVE PEAK GUARD: held while DELTA plays, so letting go doesn't jump up (dB before, during)", before, during); }
                {   // a cut: the guard never goes above 0 dB
                    q.setParam (DecantProcessor::stemId ("gain", 3), -6); again (N);
                    check (q.session.matchDb() <= 1e-4f, "LIVE PEAK GUARD: never turns up (a cut leaves it at 0 dB or below)", q.session.matchDb()); }
                q.setParam (DecantProcessor::stemId ("gain", 3), 0); }
            {   // a bounce: the host renders as fast as it can; DECANT waits for its work instead of passing the song through
                q.setNonRealtime (true); const long m0 = q.session.view().liveMisses; const auto tb = std::chrono::steady_clock::now();
                for (long i = 0; i < N; i += 512)
                {   const int b = (int) std::min (512L, N - i); juce::AudioBuffer<float> buf (2, b);
                    for (int j = 0; j < b; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                    hq.pos = 2 * N + i; q.processBlock (buf, mid); }
                const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - tb).count();
                pump (4500); const long m1 = q.session.view().liveMisses; q.setNonRealtime (false);
                check (m1 == m0, "LIVE bounce (offline, faster than real time): never passed through (s taken for the 24 s)", took, (double) (m1 - m0)); }
            {   // a decanted song lined up here: LIVE plays its own stems (at the same delay), the fader moves exactly that stem
                auto S = std::make_shared<dc::Song>(); S->sr = sr; S->n = N; S->mix = x;
                for (int k = 0; k < 4; ++k) { S->stem[(size_t) k].resize ((size_t) (2 * N)); for (long i = 0; i < N; ++i) for (int c = 0; c < 2; ++c) S->stem[(size_t) k][(size_t) (2 * i + c)] = whole[(size_t) (i * 8 + 2 * k + c)]; }
                const long long T0 = (long long) (100 * sr);
                q.session.adoptSong (S, T0, "Decanted"); pump (300);
                q.setParam ("guard", 0); q.setParam (DecantProcessor::stemId ("gain", 3), 6); q.setParam ("focus", 3);
                std::vector<float> o ((size_t) (2 * N)); const auto t2 = std::chrono::steady_clock::now();
                for (long i = 0; i < N; i += 512)
                {   const int b = (int) std::min (512L, N - i); juce::AudioBuffer<float> buf (2, b);
                    for (int j = 0; j < b; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                    hq.pos = T0 + i; q.processBlock (buf, mid);
                    for (int j = 0; j < b; ++j) { o[(size_t) (2 * (i + j))] = buf.getSample (0, j); o[(size_t) (2 * (i + j) + 1)] = buf.getSample (1, j); }
                    std::this_thread::sleep_until (t2 + std::chrono::duration<double> ((i + b) / sr)); }
                double ew = 0, ed = 0;                                  // exactly +6 dB of the song's own vocal stem, delayed
                for (long i = L + (long) sr; i < N; ++i) for (int c = 0; c < 2; ++c)
                {   const double want = x[(size_t) (2 * (i - L) + c)] + (std::pow (10.0, 6.0 / 20) - 1) * S->stem[3][(size_t) (2 * (i - L) + c)];
                    ew += want * want; ed += (o[(size_t) (2 * i + c)] - want) * (o[(size_t) (2 * i + c)] - want); }
                check (q.session.liveStems() == 1 && 10 * std::log10 (ew / (ed + 1e-30)) > 60, "LIVE on a decanted song: its own stems at the same delay, +6 dB on exactly its vocals (dB)", 10 * std::log10 (ew / (ed + 1e-30)));
                // something else plays: back to the live model
                std::vector<float> other ((size_t) (2 * 4 * sr)); juce::Random rnd (5); for (auto& v2 : other) v2 = 0.1f * (rnd.nextFloat() - 0.5f);
                const auto t3 = std::chrono::steady_clock::now();
                for (long i = 0; i < (long) (4 * sr); i += 512)
                {   juce::AudioBuffer<float> buf (2, 512); for (int j = 0; j < 512; ++j) { buf.setSample (0, j, other[(size_t) (2 * (i + j))]); buf.setSample (1, j, other[(size_t) (2 * (i + j) + 1)]); }
                    hq.pos = T0 + i; q.processBlock (buf, mid); std::this_thread::sleep_until (t3 + std::chrono::duration<double> ((i + 512) / sr)); }
                check (q.session.liveStems() == 0, "LIVE: something else playing goes back to the live model");
                q.setParam (DecantProcessor::stemId ("gain", 3), 0); }
            q.setParam ("live", 0); pump (200);
            check (q.getLatencySamples() == 0, "LIVE off: no delay any more", (double) q.getLatencySamples());
        }
    }
    {   // RESYNC, and songs that repeat: a 2 s loop over and over, then a part of its own
        auto loopSong = [&] (double loopSec, double uniqueSec)
        {   auto S = std::make_shared<dc::Song>(); S->sr = sr; const long loop = (long) (loopSec * sr), n2 = (long) ((20 + uniqueSec) * sr); S->n = n2;
            S->mix.assign ((size_t) (2 * n2), 0.0f); for (auto& v : S->stem) v.assign ((size_t) (2 * n2), 0.0f);
            juce::Random rnd (7); std::vector<float> l ((size_t) loop); for (auto& v : l) v = 0.3f * (rnd.nextFloat() - 0.5f);
            for (long i = 0; i < n2; ++i) { const float v = i < (long) (20 * sr) ? l[(size_t) (i % loop)] : 0.3f * (rnd.nextFloat() - 0.5f);
                S->mix[(size_t) (2 * i)] = S->mix[(size_t) (2 * i + 1)] = v; S->stem[2][(size_t) (2 * i)] = S->stem[2][(size_t) (2 * i + 1)] = v; }
            return S; };
        const long long T = (long long) (5 * sr);                    // the song really starts 5 s into the timeline
        {   auto S = loopSong (2.0, 10.0);
            DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); q.setParam ("guard", 0); q.session.adoptSong (S, 0, "Loops"); pump (300);
            q.session.resync(); check (q.session.lineUp() == LLONG_MIN, "RESYNC: forgets where the song was");
            play (q, hq, S->mix, (long) (16 * sr), (long) (10 * sr), 512, T + (long long) (16 * sr)); pump (300);
            for (int i = 0; i < 50 && q.session.lineUp() == LLONG_MIN; ++i) pump (100);
            std::printf ("     status: %s\n", q.session.view().status.toRawUTF8());
            check (q.session.lineUp() == T, "RESYNC in a part that repeats: listens on into the next part and finds the right place (s off)", (double) (q.session.lineUp() - T) / sr);
        }
        {   auto S = loopSong (2.0, 0.0);                             // nothing but the loop: any repeat matches
            DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); q.setParam ("guard", 0); q.session.adoptSong (S, T, "Only loops"); pump (300);
            q.session.resync();
            play (q, hq, S->mix, (long) (2 * sr), (long) (17 * sr), 512, T + (long long) (2 * sr)); pump (300);
            for (int i = 0; i < 50 && q.session.lineUp() == LLONG_MIN; ++i) pump (100);
            const long long got = q.session.lineUp(); const double off = (double) (got - T) / sr;
            check (got != LLONG_MIN && got != T && std::abs (off - 2.0 * std::round (off / 2.0)) < 1e-3, "RESYNC where every repeat matches: picks another repeat than before (s from the last place)", off);
        }
        {   // something else plays first (no match): it keeps listening and lines up when the song comes
            auto S = loopSong (2.0, 10.0);
            DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 512); q.setParam ("guard", 0); q.session.adoptSong (S, 0, "Loops"); pump (300);
            q.session.resync();
            std::vector<float> other ((size_t) (2 * 8 * sr)); juce::Random rnd (99); for (auto& v2 : other) v2 = 0.2f * (rnd.nextFloat() - 0.5f);
            for (int rep = 0; rep < 2; ++rep)                         // twice, each time while the worker looks at the last try
            {   play (q, hq, other, 0, (long) (6 * sr), 512, (long long) (60 * sr) + rep * (long long) (10 * sr)); pump (400); }
            const bool none = q.session.lineUp() == LLONG_MIN;
            play (q, hq, S->mix, (long) (20 * sr), (long) (9 * sr), 512, T + (long long) (20 * sr)); pump (300);
            for (int i = 0; i < 50 && q.session.lineUp() == LLONG_MIN; ++i) pump (100);
            check (none && q.session.lineUp() == T, "lining up after something else played first: no false match, then the right place (s off)", (double) (q.session.lineUp() - T) / sr);
        }
    }
    {   // the editor opens, draws and closes
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* de = dynamic_cast<DecantEditor*> (ed.get()); de->ui().pullNow();
        for (auto pg : { dui::UI::Page::main, dui::UI::Page::room, dui::UI::Page::exporter }) { de->ui().showPage (pg); auto img = ed->createComponentSnapshot (ed->getLocalBounds()); (void) img; }
        ed->setSize (450, 280); ed->setSize (1800, 1120);
        check (true, "the editor opens, draws every page and resizes");
    }
    if (const char* model = std::getenv ("DECANT_MODEL"))
    {   // the whole road with the real separator: load a song file, decant it, play it on the track, line up, balance
        const char* file = std::getenv ("DECANT_SONG");
        DecantProcessor q; Head hq; q.setPlayHead (&hq); q.prepareToPlay (44100, 512);
        q.session.setModel (juce::File (model)); q.session.loadSong (juce::File (file));
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        pump (500); while (q.session.busy() || q.session.view().stage == dc::Stage::separating) pump (500);
        const auto v = q.session.view();
        check (v.hasSong && v.stage == dc::Stage::ready, "real separation: the song file is decanted", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, v.songSeconds);
        juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (file)));
        const long fn = (long) r->lengthInSamples; juce::AudioBuffer<float> b (2, (int) fn); r->read (&b, 0, (int) fn, 0, true, true);
        std::vector<float> mix ((size_t) (2 * fn)); for (long i = 0; i < fn; ++i) { mix[(size_t) (2 * i)] = b.getSample (0, (int) i); mix[(size_t) (2 * i + 1)] = b.getSample (1, (int) i); }
        // the song sits 3 s into the timeline; play from 8 s so DECANT can find it
        const long long at = 3 * 44100; play (q, hq, mix, 8 * 44100, 6 * 44100, 512, at + 8 * 44100); pump (300);
        for (int i = 0; i < 100 && q.session.view().status.startsWith ("Ready."); ++i) pump (100);
        play (q, hq, mix, 14 * 44100, 2 * 44100, 512, at + 14 * 44100);
        check (q.session.inSync(), "real separation: lined up with the track by itself", q.session.view().status.length());
        q.setParam ("target", 1); q.setParam ("amount", 100); q.setParam ("trim3", 3); q.setParam ("trim1", -2); settle (q);
        const auto w = q.session.view();
        check (std::abs (w.plan.heardDb[3] - w.plan.heardDb[0] - 3.0) < 0.6 && std::abs (w.plan.heardDb[1] - w.plan.heardDb[0] + 2.0) < 0.6, "real separation: the plan lifts the vocals and lowers the bass", w.plan.heardDb[3], w.plan.heardDb[1]);
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
