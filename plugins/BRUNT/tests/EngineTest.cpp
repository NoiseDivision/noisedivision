// BrTest: measured checks of the BRUNT engine and plugin. Prints "ok ..." or "FAIL ..." per check; exit code 1 on any failure.
#include "Common.h"
using namespace tw;
static int fails = 0, oks = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); ok ? ++oks : ++fails; }
static juce::String f1 (double v) { return juce::String (v, 1); }
static double crest (const juce::AudioBuffer<float>& b, int a, int e) { return sig::peakDb (b, a, e) - sig::rmsDb (b, a, e); }
// energy above / below a frequency, by a one-pole split (rough, for comparisons only)
static double bandDb (const juce::AudioBuffer<float>& b, double sr, double hz, bool above)
{
    const double k = 1 - std::exp (-2 * 3.14159265 * hz / sr); double lp = 0, s = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) { const double x = b.getSample (0, i); lp += k * (x - lp); const double v = above ? x - lp : lp; s += v * v; }
    return 10 * std::log10 (s / b.getNumSamples() + 1e-30);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000; const auto drums = sig::drums (sr, 8); const int A = (int) (2 * sr), E = (int) (8 * sr);
    {
        BruntProcessor p; p.setParam ("twoLines", 1); juce::AudioBuffer<float> s (2, (int) sr); s.clear(); runThrough (p, s, sr);
        check (s.getMagnitude (0, s.getNumSamples()) == 0, "silence in: exact silence out");
        juce::AudioBuffer<float> bad (2, 512); bad.clear(); bad.setSample (0, 10, std::numeric_limits<float>::quiet_NaN()); bad.setSample (1, 11, std::numeric_limits<float>::infinity());
        runThrough (p, bad, sr, 512, false); auto v = drums; runThrough (p, v, sr, 512, false);
        bool fin = true; for (int i = 0; i < v.getNumSamples(); ++i) fin = fin && std::isfinite (v.getSample (0, i)); check (fin, "a NaN and an infinity from upstream: the output stays finite");
    }
    {   // nothing shaped: DELTA is silent, the level is the same, and the sound is 2 ms late as reported
        BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); auto o = drums; runThrough (p, o, sr);
        check (p.getLatencySamples() == 96, "latency reported: 96 samples (2 ms)");
        check (std::abs (sig::rmsDb (o, A, E) - sig::rmsDb (drums, A, E)) < 0.05, "flat lines, PUNCH and AIR at 0: the level is unchanged (" + juce::String (sig::rmsDb (o, A, E) - sig::rmsDb (drums, A, E), 3) + " dB)");
        BruntProcessor d; d.setParam ("twoLines", 1); d.setParam ("clip", 0); d.delta = 1; auto e = drums; runThrough (d, e, sr);
        check (e.getMagnitude (0, e.getNumSamples()) < 1.0e-6f, "and DELTA is silent");
        juce::AudioBuffer<float> imp (2, 4096); imp.clear(); imp.setSample (0, 100, 1.0f); imp.setSample (1, 100, 1.0f); BruntProcessor q; q.setParam ("twoLines", 1); q.setParam ("clip", 0); q.setParam ("split", 60); runThrough (q, imp, sr);
        int at = 0; float best = 0; for (int i = 0; i < 4096; ++i) if (std::abs (imp.getSample (0, i)) > best) { best = std::abs (imp.getSample (0, i)); at = i; }
        check (at == 196, "a click comes out exactly 96 samples later (at " + juce::String (at) + ")");
    }
    {   // the lines do what they say
        BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); p.setLines (start (0).high, start (0).low); auto snap = drums; runThrough (p, snap, sr);
        BruntProcessor q; q.setParam ("twoLines", 1); q.setParam ("clip", 0); q.setLines (start (1).high, start (1).low); auto soft = drums; runThrough (q, soft, sr);
        BruntProcessor r; r.setParam ("twoLines", 1); r.setParam ("clip", 0); r.setLines (start (2).high, start (2).low); auto lng = drums; runThrough (r, lng, sr);
        const double c0 = crest (drums, A, E), c1 = crest (snap, A, E), c2 = crest (soft, A, E);
        check (c1 > c0 + 1.0, "SNAP: more peak-to-average (" + f1 (c0) + " -> " + f1 (c1) + " dB)");
        check (c2 < c0 - 1.0, "SOFTEN: less (" + f1 (c0) + " -> " + f1 (c2) + " dB)");
        check (sig::rmsDb (lng, A, E) > sig::rmsDb (drums, A, E) + 0.5 && sig::peakDb (lng, A, E) < sig::peakDb (drums, A, E) + 1.0, "LONGER: more body (" + f1 (sig::rmsDb (lng, A, E) - sig::rmsDb (drums, A, E)) + " dB), the peaks about where they were");
        check (p.engine.meters.hits.load() > 20, "hits found in 8 s of the loop: " + juce::String (p.engine.meters.hits.load()));
    }
    {   // LOUD and QUIET choose which hits are shaped: +12 dB on everything for 300 ms, measured on the kicks and on the hats
        auto run = [&] (int hits) { BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); p.setParam ("hits", (float) hits); p.setLines ({ { 0, 12 }, { 300, 12 } }, { { 0, 12 }, { 300, 12 } }); auto o = drums; runThrough (p, o, sr); return o; };
        const auto all = run (0), loud = run (1), quiet = run (2); const int lat = 96;
        auto seg = [&] (const juce::AudioBuffer<float>& b, double t0, double t1) { return sig::rmsDb (b, (int) (t0 * sr) + lat, (int) (t1 * sr) + lat) - sig::rmsDb (drums, (int) (t0 * sr), (int) (t1 * sr)); };
        const double kA = seg (all, 4.0, 4.1), kL = seg (loud, 4.0, 4.1), kQ = seg (quiet, 4.0, 4.1);       // a kick at 4.000 s
        const double hA = seg (all, 4.375, 4.42), hL = seg (loud, 4.375, 4.42), hQ = seg (quiet, 4.375, 4.42);  // a hat alone at 4.375 s
        check (kA > 10 && kL > 10 && std::abs (kQ) < 1.5, "the kick: ALL " + f1 (kA) + " dB, LOUD " + f1 (kL) + " dB, QUIET " + f1 (kQ) + " dB");
        check (hA > 8 && hQ > 8 && hL < hA - 6, "a hat: ALL " + f1 (hA) + " dB, LOUD " + f1 (hL) + " dB, QUIET " + f1 (hQ) + " dB");
    }
    {   // PUNCH fattens the low end, AIR lifts the top, CLIP-SAFE keeps the ceiling
        BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); p.setParam ("punch", 60); auto o = drums; runThrough (p, o, sr);
        check (bandDb (o, sr, 150, false) > bandDb (drums, sr, 150, false) + 1.0, "PUNCH 60 %: the low end is " + f1 (bandDb (o, sr, 150, false) - bandDb (drums, sr, 150, false)) + " dB louder");
        BruntProcessor q; q.setParam ("twoLines", 1); q.setParam ("clip", 0); q.setParam ("air", 60); auto a = drums; runThrough (q, a, sr);
        check (bandDb (a, sr, 8000, true) > bandDb (drums, sr, 8000, true) + 1.0 && std::abs (bandDb (a, sr, 150, false) - bandDb (drums, sr, 150, false)) < 0.3, "AIR 60 %: the top is " + f1 (bandDb (a, sr, 8000, true) - bandDb (drums, sr, 8000, true)) + " dB louder, the low end unchanged");
        for (int c = 1; c <= 2; ++c)
        {
            BruntProcessor z; z.setParam ("twoLines", 1); z.setParam ("clip", (float) c); z.setParam ("ceiling", -3.0f); z.setParam ("out", 12.0f); z.setLines (start (0).high, start (0).low); auto h = drums; runThrough (z, h, sr);
            check (sig::peakDb (h, 0, h.getNumSamples()) <= -2.99, juce::String (c == 1 ? "SOFT" : "HARD") + ", ceiling -3 dB, pushed 12 dB: the peak is " + juce::String (sig::peakDb (h, 0, h.getNumSamples()), 2) + " dBFS");
        }
    }
    {   // where the hits are found, no look-ahead, level match
        auto count = [&] (int trig) { BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("trigger", (float) trig); auto o = drums; runThrough (p, o, sr); return p.engine.meters.hits.load(); };
        const int full = count (0), lows = count (1);
        check (lows == 24 && full == 32, "found in the low band only: " + juce::String (lows) + " hits (the kicks and snares, not the hats) instead of " + juce::String (full));
        {
            BruntProcessor p; p.setParam ("twoLines", 1); auto lay = p.getBusesLayout(); lay.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); const bool okLay = p.setBusesLayout (lay);
            p.setParam ("trigger", 3); p.setParam ("clip", 0); p.setLines ({ { 0, -12 }, { 250, -12 }, { 300, 0 } }, { { 0, -12 }, { 250, -12 }, { 300, 0 } }); p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512); juce::MidiBuffer m; double on = 0, off = 0;
            for (int s = 0; s + 512 <= (int) (4 * sr); s += 512)
            {
                juce::AudioBuffer<float> b (4, 512); for (int i = 0; i < 512; ++i) { const float v = 0.3f * (float) std::sin (2 * 3.14159265 * 110.0 * (s + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); b.setSample (2, i, drums.getSample (0, s + i)); b.setSample (3, i, drums.getSample (1, s + i)); }
                p.processBlock (b, m); const double t = std::fmod ((double) s / sr, 0.5); if (s > (int) sr) { if (t > 0.03 && t < 0.1) on = std::max (on, (double) b.getMagnitude (0, 0, 512)); if (t > 0.42 && t < 0.46) off = std::max (off, (double) b.getMagnitude (0, 0, 512)); }
            }
            check (okLay && on < 0.12 && off > 0.2, "found in the sidechain: a steady bass note ducks when the other track's drums hit (" + juce::String (on, 2) + " after a hit, " + juce::String (off, 2) + " between)");
        }
        {
            BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("ahead", 0); p.setParam ("clip", 0); p.setParam ("split", 60); juce::AudioBuffer<float> imp (2, 4096); imp.clear(); imp.setSample (0, 100, 1.0f); imp.setSample (1, 100, 1.0f); runThrough (p, imp, sr);
            int at = 0; float best = 0; for (int i = 0; i < 4096; ++i) if (std::abs (imp.getSample (0, i)) > best) { best = std::abs (imp.getSample (0, i)); at = i; }
            check (p.getLatencySamples() == 0 && at == 100, "look-ahead off: no latency reported and none measured");
            BruntProcessor q; q.setParam ("twoLines", 1); q.setParam ("ahead", 0); q.setParam ("clip", 0); q.setLines (start (0).high, start (0).low); auto o = drums; runThrough (q, o, sr);
            check (crest (o, A, E) > crest (drums, A, E) + 0.7, "and SNAP still adds peak-to-average (" + f1 (crest (drums, A, E)) + " -> " + f1 (crest (o, A, E)) + " dB)");
        }
        {
            BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); p.setParam ("match", 1); p.setLines ({ { 0, 9 }, { 300, 9 } }, { { 0, 9 }, { 300, 9 } }); auto o = drums; runThrough (p, o, sr);
            const double d = sig::rmsDb (o, (int) (5 * sr), E) - sig::rmsDb (drums, (int) (5 * sr), E);
            check (std::abs (d) < 1.0, "LEVEL MATCH with +9 dB drawn on everything: the result is " + f1 (d) + " dB from the unshaped level");
        }
    }
    {   // the kept hits, and the window's redraw of one against the engine itself
        BruntProcessor p; p.setParam ("twoLines", 1); p.setParam ("clip", 0); p.loadPreset ("KICK, MORE CLICK, LONGER BODY"); auto o = drums; runThrough (p, o, sr);
        std::vector<float> lo, hi; float pk = 0; const int kept = std::min (p.engine.meters.hits.load(), (int) kSlots); bool got = false; int idx = -1;
        for (int i = kept - 1; i >= 0 && ! got; --i) if (p.engine.readHit (i, lo, pk) && pk > 0.5f && (int) lo.size() > 14000) { got = true; idx = i; }
        check (got, "a kick is among the kept hits (hit " + juce::String (idx + 1) + " of " + juce::String (kept) + ", " + juce::String ((int) lo.size()) + " samples, peak " + juce::String (pk, 2) + ")");
        if (got)
        {
            int first = 0; for (int i = 0; i < (int) lo.size(); ++i) if (std::abs (lo[(size_t) i]) > 0.05f) { first = i; break; }
            check (std::abs (first - p.engine.preSamples()) < 96, "it starts 10 ms into the kept stretch (at " + juce::String (first * 1000.0 / sr, 1) + " ms)");
            std::vector<float> y (lo.size()), a (lo.size()), b (lo.size()), l2 (lo.size()); hi.resize (lo.size());
            renderHit (lo.data(), (int) lo.size(), sr, p.engine.preSamples(), p.settings(), y.data());
            splitForView (lo.data(), (int) lo.size(), sr, p.settings().splitHz, l2.data(), hi.data()); splitForView (y.data(), (int) y.size(), sr, p.settings().splitHz, a.data(), b.data());   // (before and after, taken apart the way the window does)
            double in = 0, out = 0; for (size_t i = 480; i < 480 + 1440; ++i) { in += hi[i] * hi[i]; out += b[i] * b[i]; }
            check (10 * std::log10 (out / in) > 3.0, "redrawn through the lines: its click (first 30 ms, high band) is " + f1 (10 * std::log10 (out / in)) + " dB louder");
        }
    }
    {   // other rates, a mono track, save and reload
        for (double r : { 44100.0, 96000.0, 192000.0 })
        {
            BruntProcessor p; p.setParam ("twoLines", 1); p.loadPreset ("DRUM LOOP, PUNCHIER"); auto o = sig::drums (r, 3); runThrough (p, o, r, 333);
            bool fin = true; for (int i = 0; i < o.getNumSamples(); ++i) fin = fin && std::isfinite (o.getSample (0, i));
            std::vector<float> lo; float pk; const bool hit = p.engine.readHit (0, lo, pk);
            check (fin && o.getMagnitude (0, o.getNumSamples()) <= 1.0f && hit && (int) lo.size() <= kCapLen, juce::String (r / 1000, 1) + " kHz, blocks of 333: finite, under the ceiling, hits kept (" + juce::String ((int) lo.size()) + " samples)");
        }
        BruntProcessor mo; mo.setParam ("twoLines", 1); auto lay = mo.getBusesLayout(); lay.inputBuses.getReference (0) = juce::AudioChannelSet::mono(); lay.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        const bool okMono = mo.setBusesLayout (lay); juce::AudioBuffer<float> one (1, (int) (3 * sr)); one.copyFrom (0, 0, drums, 0, 0, one.getNumSamples()); runThrough (mo, one, sr);
        check (okMono && one.getMagnitude (0, one.getNumSamples()) > 0.1f, "a mono track works");
        BruntProcessor a; a.setParam ("twoLines", 1); a.loadPreset ("SNARE, MORE CRACK"); Line l = a.line (1); l.p[0].db = 11.5f; a.setLine (1, l); juce::MemoryBlock mb; a.getStateInformation (mb);
        BruntProcessor b; b.setParam ("twoLines", 1); b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.line (1).n == 4 && std::abs (b.line (1).p[0].db - 11.5f) < 0.01f && std::abs (b.param ("air") - 30) < 0.01f && b.presetName() == "SNARE, MORE CRACK", "the lines, the knobs and the preset name survive save and reload");
        for (auto& f : factory()) { BruntProcessor q; q.setParam ("twoLines", 1); if (! q.loadPreset (f.name)) check (false, juce::String ("preset does not load: ") + f.name); }
        check (true, juce::String ((int) factory().size()) + " factory presets load");
    }
    {   // SPLIT OFF: one line, and no band split anywhere in the signal
        { BruntProcessor fresh; check (fresh.param ("twoLines") < 0.5f, "a new BRUNT starts with the split off"); }
        BruntProcessor p; p.setParam ("clip", 0); auto o = drums; runThrough (p, o, sr);
        double worst = 0; for (int i = 96; i < o.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (o.getSample (0, i) - drums.getSample (0, i - 96)));
        check (worst == 0.0 && p.getLatencySamples() == 96, "SPLIT OFF, flat line: the output is the input sample for sample, 96 samples later (largest difference " + juce::String (worst, 9) + ")");
        BruntProcessor q; q.setParam ("clip", 0); q.setParam ("twoLines", 0); q.setFull (start (0).high); auto sn = drums; runThrough (q, sn, sr);
        check (crest (sn, A, E) > crest (drums, A, E) + 0.5, "SPLIT OFF, SNAP on the one line: peak-to-average " + f1 (crest (drums, A, E)) + " to " + f1 (crest (sn, A, E)) + " dB");
        BruntProcessor r; r.setParam ("clip", 0); r.setParam ("twoLines", 0); r.setParam ("punch", 60); auto pw = drums; runThrough (r, pw, sr);
        BruntProcessor r2; r2.setParam ("clip", 0); r2.setParam ("twoLines", 1); r2.setParam ("punch", 60); auto pb = drums; runThrough (r2, pb, sr);
        const double topOff = bandDb (pw, sr, 3000, true) - bandDb (drums, sr, 3000, true), topOn = bandDb (pb, sr, 3000, true) - bandDb (drums, sr, 3000, true);
        check (topOff > topOn + 0.5, "SPLIT OFF, PUNCH 60 works on the whole sound: the top changes by " + f1 (topOff) + " dB (" + f1 (topOn) + " dB with the split on)");
        BruntProcessor t; t.setParam ("clip", 0); t.setParam ("twoLines", 0); t.setParam ("trigger", 1); auto tr = drums; runThrough (t, tr, sr);
        check (t.engine.meters.hits.load() == 32, "SPLIT OFF with hits set to be found in the low band: they are found in the whole sound (" + juce::String (t.engine.meters.hits.load()) + " hits)");
        BruntProcessor a; a.setParam ("twoLines", 0); a.setFull (start (0).high); juce::MemoryBlock mb; a.getStateInformation (mb); BruntProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.param ("twoLines") < 0.5f && std::abs (b.line (2).p[0].db - 6.0f) < 0.01f && b.line (2).n == 4, "SPLIT OFF and its line survive save and reload");
        b.setParam ("twoLines", 0); b.loadPreset ("KICK, MORE CLICK, LONGER BODY"); const int m1 = (int) b.param ("twoLines"); b.loadPreset ("MORE ATTACK"); const int m0 = (int) b.param ("twoLines");
        check (m1 == 1 && m0 == 0 && std::abs (b.line (2).p[0].db - 6.0f) < 0.01f && b.line (0).flat() && b.line (1).flat(), "each preset says whether it has one line or two: KICK, MORE CLICK has two, MORE ATTACK has one");
        {   // every preset is consistent with its split, and the one-line presets do what their names say
            bool consistent = true; int one = 0, two = 0;
            for (auto& f : factory())
            {
                Line full; full.n = 0; for (auto& q : f.full) full.p[full.n++] = q; Line lo, hi; lo.n = hi.n = 0; for (auto& q : f.low) lo.p[lo.n++] = q; for (auto& q : f.high) hi.p[hi.n++] = q;
                if (f.mode == 0) { ++one; consistent = consistent && lo.flat() && hi.flat(); } else { ++two; consistent = consistent && full.flat() && ! (lo.flat() && hi.flat()); }
            }
            check (consistent && one == 14 && two == 12, juce::String (one) + " presets with one line (one of them the empty default), " + juce::String (two) + " with two lines, each with only its own lines drawn");
            auto crestOf = [&] (const char* name) { BruntProcessor r; r.setParam ("clip", 0); r.loadPreset (name); r.setParam ("clip", 0); auto v = drums; runThrough (r, v, sr); return crest (v, A, E); };
            const double c0 = crest (drums, A, E), up = crestOf ("MORE ATTACK"), lot = crestOf ("A LOT MORE ATTACK"), dn = crestOf ("SOFTER ATTACK"), back = crestOf ("PUSHED FURTHER BACK");
            check (lot > up + 0.5 && up > c0 + 0.5 && dn < c0 - 0.5 && back < c0 - 0.5, "peak-to-average, from " + f1 (c0) + " dB: MORE ATTACK " + f1 (up) + ", A LOT MORE ATTACK " + f1 (lot) + ", SOFTER ATTACK " + f1 (dn) + ", PUSHED FURTHER BACK " + f1 (back));
            auto tailOf = [&] (const char* name) { BruntProcessor r; r.loadPreset (name); r.setParam ("clip", 0); auto v = drums; runThrough (r, v, sr); double e = 0, d = 0; const int step = (int) (0.125 * sr);
                for (int h = 16; h < 60; ++h) if (h % 8 == 0) for (int i = h * step + 96 + (int) (0.12 * sr); i < h * step + 96 + (int) (0.24 * sr); ++i) { e += (double) v.getSample (0, i) * v.getSample (0, i); d += (double) drums.getSample (0, i - 96) * drums.getSample (0, i - 96); } return 10 * std::log10 (e / d); };
            const double longer = tailOf ("LONGER BODY"), shorter = tailOf ("SHORTER AND TIGHTER"), cutoff = tailOf ("CUT THE TAIL OFF");
            check (longer > 2.0 && shorter < -4.0 && cutoff < shorter - 3.0, "the kick, 120 to 240 ms after it starts: LONGER BODY " + f1 (longer) + " dB, SHORTER AND TIGHTER " + f1 (shorter) + " dB, CUT THE TAIL OFF " + f1 (cutoff) + " dB");
        }
        {   // two lines with nothing drawn: a low tone keeps its level and is not late (a conventional crossover let it out 2.7 ms late)
            const int N = 48000; juce::AudioBuffer<float> t (2, N), u (2, N);
            for (int i = 0; i < N; ++i) { const float v = 0.5f * (float) std::sin (2 * 3.14159265358979 * 90.0 * i / sr); for (int c = 0; c < 2; ++c) { t.setSample (c, i, v); u.setSample (c, i, v); } }
            BruntProcessor s1; s1.setParam ("clip", 0); s1.setParam ("twoLines", 1); runThrough (s1, t, sr);
            double a = 0, bb = 0, c2 = 0, d = 0; for (int i = 24000; i < 43200; ++i) { const double sn = std::sin (2 * 3.14159265358979 * 90.0 * i / sr), cs = std::cos (2 * 3.14159265358979 * 90.0 * i / sr); a += u.getSample (0, i) * sn; bb += u.getSample (0, i) * cs; c2 += t.getSample (0, i) * sn; d += t.getSample (0, i) * cs; }
            double ph = std::atan2 (d, c2) - std::atan2 (bb, a); while (ph > 3.14159265358979) ph -= 2 * 3.14159265358979; while (ph < -3.14159265358979) ph += 2 * 3.14159265358979; const double ms = -ph / (2 * 3.14159265358979 * 90.0) * 1000.0 - 2.0;      // (less the 2 ms look-ahead)
            check (std::abs (10 * std::log10 ((c2 * c2 + d * d) / (a * a + bb * bb))) < 0.001 && std::abs (ms) < 0.01, "two lines, nothing drawn: a 90 Hz tone keeps its level and comes out " + juce::String (std::abs (ms), 2) + " ms late");
        }
    }
    {   // two lines: two bands that add back to exactly what came in
        BruntProcessor p; p.setParam ("clip", 0); p.setParam ("twoLines", 1); auto o = drums; runThrough (p, o, sr);
        double worst = 0; for (int i = 96; i < o.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (o.getSample (0, i) - drums.getSample (0, i - 96)));
        check (worst < 1.0e-6 && p.getLatencySamples() == 96, "two lines, flat lines: the output is the input, 96 samples later (largest difference " + juce::String (worst, 9) + ")");
        BruntProcessor q; q.setParam ("clip", 0); q.setParam ("twoLines", 1); q.setLines (start (0).high, start (0).low); auto sn = drums; runThrough (q, sn, sr);
        check (crest (sn, A, E) > crest (drums, A, E) + 0.5, "two lines, SNAP: peak-to-average " + f1 (crest (drums, A, E)) + " to " + f1 (crest (sn, A, E)) + " dB");
        // the lines keep to their own side: raise the high line by 12 dB for the whole hit and see how much low end comes with it
        auto lowGain = [&] { BruntProcessor r; r.setParam ("clip", 0); r.setParam ("twoLines", 1); r.setLines ({ { 0, 12 }, { 300, 12 } }, { { 0, 0 }, { 300, 0 } }); auto v = drums; runThrough (r, v, sr); return bandDb (v, sr, 80, false) - bandDb (drums, sr, 80, false); };
        const double lc = lowGain();
        check (lc < 1.0, "the high line raised by 12 dB brings " + f1 (lc) + " dB of low end with it");
        {   // equal lines are a plain level change: both lines at +6 dB for the whole hit, measured on the kick at 3.625 s, 20 to 200 ms in
            BruntProcessor r; r.setParam ("clip", 0); r.setParam ("twoLines", 1); r.setLines ({ { 0, 6 }, { 300, 6 } }, { { 0, 6 }, { 300, 6 } }); auto v = drums; runThrough (r, v, sr);
            const int k0 = (int) (3.625 * sr) + (int) (0.02 * sr), k1 = (int) (3.625 * sr) + (int) (0.2 * sr); double worst = 0;
            for (int i = k0; i < k1; ++i) if (std::abs (drums.getSample (0, i)) > 0.02f) worst = std::max (worst, std::abs (20 * std::log10 (std::abs (v.getSample (0, i + 96) / drums.getSample (0, i))) - 6.0));
            check (worst < 0.02, "two lines, both lines at +6 dB: every sample of the hit is 6 dB up (largest error " + juce::String (worst, 3) + " dB), so equal lines are a plain level change");
        }
        {   // PUNCH works on the low end only, and band listening and band hit-finding work without a split in the signal
            BruntProcessor r; r.setParam ("clip", 0); r.setParam ("twoLines", 1); r.setParam ("punch", 60); auto v = drums; runThrough (r, v, sr);
            const double lowUp = bandDb (v, sr, 150, false) - bandDb (drums, sr, 150, false), topUp = bandDb (v, sr, 3000, true) - bandDb (drums, sr, 3000, true);
            check (lowUp > 1.5 && std::abs (topUp) < 0.5, "two lines, PUNCH 60: the low end is " + f1 (lowUp) + " dB louder, the top changes by " + f1 (topUp) + " dB");
            BruntProcessor t; t.setParam ("clip", 0); t.setParam ("twoLines", 1); t.setParam ("trigger", 1); auto tv = drums; runThrough (t, tv, sr);
            check (t.engine.meters.hits.load() < 32 && t.engine.meters.hits.load() >= 16, "two lines, hits found in the low end only: " + juce::String (t.engine.meters.hits.load()) + " hits instead of 32");
            BruntProcessor h; h.setParam ("clip", 0); h.setParam ("twoLines", 1); h.solo = (int) soloLow; auto hv = drums; runThrough (h, hv, sr);
            const double dc = bandDb (drums, sr, 3000, true) - bandDb (hv, sr, 3000, true);
            check (dc > 15.0, "two lines, hear only LOW BAND: the top is " + f1 (dc) + " dB down (by a rough measure)");
        }
        BruntProcessor a; a.setParam ("twoLines", 1); juce::MemoryBlock mb; a.getStateInformation (mb); BruntProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check ((int) b.param ("twoLines") == 1, "the two-line switch survives save and reload");
    }
    std::printf ("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
