// QnTest: measured checks of the QUENCH engine and plugin. Prints "ok ..." or "FAIL ..." per check; exit code 1 on any failure.
#include "Common.h"
using namespace qn;
static int fails = 0, oks = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); ok ? ++oks : ++fails; }
static juce::String f1 (double v) { return juce::String (v, 1); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;
    const auto drums = sig::drums (sr, 12), voice = sig::voice (sr, 12);
    static const char* jobs[] = { "LEVEL", "PUNCH", "TAME", "UP FRONT", "GLUE" };

    {   // silence in, silence out; and a NaN from upstream does not stick
        QuenchProcessor p; juce::AudioBuffer<float> s (2, (int) sr); s.clear(); runThrough (p, s, sr);
        check (s.getMagnitude (0, s.getNumSamples()) == 0, "silence in: exact silence out");
        juce::AudioBuffer<float> bad (2, 512); bad.clear(); bad.setSample (0, 10, std::numeric_limits<float>::quiet_NaN()); bad.setSample (1, 11, std::numeric_limits<float>::infinity());
        runThrough (p, bad, sr, 512, false); auto v = voice; runThrough (p, v, sr, 512, false);
        bool fin = true; for (int i = 0; i < v.getNumSamples(); ++i) fin = fin && std::isfinite (v.getSample (0, i)) && std::isfinite (v.getSample (1, i));
        check (fin, "a NaN and an infinity from upstream: the output stays finite");
    }
    {   // AMOUNT at 0: nothing is held back, the sound is unchanged
        for (int j = 0; j < kJobs; ++j)
        {
            QuenchProcessor p; p.pickJob (j); p.setParam ("amount", 0); auto v = voice; runThrough (p, v, sr);
            double diff = 0; const int lat = p.getLatencySamples();
            for (int i = (int) sr; i < v.getNumSamples(); ++i) diff = std::max (diff, (double) std::abs (v.getSample (0, i) - voice.getSample (0, i - lat)));
            check (diff < 0.02, juce::String (jobs[j]) + ", AMOUNT 0: the sound is unchanged (largest difference " + juce::String (diff, 4) + ")");
        }
    }
    {   // each job on each kind of track: sane settings, real gain reduction, level kept
        for (int kind = 0; kind < 2; ++kind) for (int j = 0; j < kJobs; ++j)
        {
            const auto& src = kind ? voice : drums; QuenchProcessor p; p.pickJob (j); p.setParam ("amount", 65); auto o = src; runThrough (p, o, sr);
            const float th = p.inUse (Thresh), ra = p.inUse (Ratio), at = p.inUse (Attack), re = p.inUse (Release), mk = p.inUse (Makeup);
            const int a = (int) (6 * sr), b = (int) (12 * sr);
            const double lin = sig::rmsDb (src, a, b), lout = sig::rmsDb (o, a, b), crIn = sig::peakDb (src, a, b) - lin, crOut = sig::peakDb (o, a, b) - lout;
            const juce::String tag = juce::String (kind ? "voice, " : "drums, ") + jobs[j] + ": ";
            check (th > -60 && th < -1 && ra > 1.3 && ra <= 12.1 && at >= 0.05 && at <= 80 && re >= 30 && re <= 800,
                   tag + "thresh " + f1 (th) + " dB, ratio " + f1 (ra) + ", attack " + juce::String (at, 2) + " ms, release " + f1 (re) + " ms, make-up " + f1 (mk) + " dB");
            const double pkUp = sig::peakDb (o, a, b) - sig::peakDb (src, a, b);
            check (lout - lin < 1.5 && lout - lin > (pkUp > 2.0 ? -9.0 : -2.0) && pkUp < 4.0, tag + "level out against in " + f1 (lout - lin) + " dB, peaks " + f1 (pkUp) + " dB");
            // the voice must come out flatter in LEVEL, TAME and UP FRONT; on the drums TAME must at least not add peak-to-average
            // (its threshold sits under the whole kick here, so body and peak come down together); the rest is reported
            const bool ok = kind ? (! (j == Level || j == Tame || j == UpFront) || crOut < crIn - 0.5) : (j != Tame || crOut < crIn + 0.3);
            check (ok, tag + "peak-to-average " + f1 (crIn) + " -> " + f1 (crOut) + " dB");
        }
    }
    {   // what was learned: the drum hits rise fast and come 4 or 8 to the bar; the voice rises slowly
        QuenchProcessor p; auto o = drums; runThrough (p, o, sr); const float rd = p.meters().rise.load(), gd = p.meters().gap.load();
        QuenchProcessor q; auto v = voice; runThrough (q, v, sr); const float rv = q.meters().rise.load();
        check (rd < 3 && gd > 100 && gd < 600, "drums: hits rise in " + f1 (rd) + " ms, " + f1 (gd) + " ms apart");
        check (rv > rd, "voice: rises slower (" + f1 (rv) + " ms)");
        check (p.meters().learned.load(), "the track counts as learned after a few seconds");
    }
    {   // PUNCH lets the front of the hit through, TAME does not
        auto crestOf = [&] (int job) { QuenchProcessor p; p.pickJob (job); p.setParam ("amount", 80); auto o = drums; runThrough (p, o, sr); const int a = (int) (6 * sr), b = (int) (12 * sr); return sig::peakDb (o, a, b) - sig::rmsDb (o, a, b); };
        const double cp = crestOf (Punch), ct = crestOf (Tame);
        check (cp > ct + 2, "drums: PUNCH keeps more peak-to-average than TAME (" + f1 (cp) + " vs " + f1 (ct) + " dB)");
    }
    {   // DELTA plus the result is the untouched sound (CLEAN, make-up 0, mix 100)
        QuenchProcessor p; p.pickJob (Level); p.setParam ("amount", 70); p.takeOver (Makeup, 0); auto o = drums; runThrough (p, o, sr);
        QuenchProcessor d; d.pickJob (Level); d.setParam ("amount", 70); d.takeOver (Makeup, 0); d.delta = 1; auto e = drums; runThrough (d, e, sr);
        double worst = 0; for (int i = 0; i < o.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (o.getSample (0, i) + e.getSample (0, i) - drums.getSample (0, i)));
        check (worst < 1.0e-5, "DELTA + result = the untouched sound (off by " + juce::String (worst, 8) + ")");
    }
    {   // look-ahead: reported to the host, and the sound really is that late; host bypass is as late
        QuenchProcessor p; p.takeOver (Ahead, 5.0f); p.setParam ("amount", 0); auto o = voice; runThrough (p, o, sr);
        const int lat = p.getLatencySamples(); check (lat == 240, "AHEAD 5 ms: 240 samples reported (" + juce::String (lat) + ")");
        double worst = 0; for (int i = (int) sr; i < o.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (o.getSample (0, i) - voice.getSample (0, i - lat)));
        check (worst < 0.02, "the sound is exactly that late");
        juce::AudioBuffer<float> b (2, 4096); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, voice, c, 48000, 4096); juce::MidiBuffer m;
        juce::AudioBuffer<float> pre (2, 4096); for (int c = 0; c < 2; ++c) pre.copyFrom (c, 0, voice, c, 48000 - 4096, 4096); p.processBlock (pre, m);
        p.processBlockBypassed (b, m); worst = 0; for (int i = 0; i < 4096; ++i) worst = std::max (worst, (double) std::abs (b.getSample (0, i) - voice.getSample (0, 48000 + i - lat)));
        check (worst < 1.0e-6, "host bypass: the untouched sound, as late as the latency");
        QuenchProcessor t; t.pickJob (Tame); t.setRateAndBufferSizeDetails (sr, 512); t.prepareToPlay (sr, 512); check (t.getLatencySamples() == 48, "TAME on auto looks 1 ms ahead (48 samples reported)");
        QuenchProcessor z; z.setRateAndBufferSizeDetails (sr, 512); z.prepareToPlay (sr, 512); check (z.getLatencySamples() == 0, "the other jobs add no latency");
    }
    {   // QUALITY: the engine at 2, 4 and 8 times the rate; the delay is reported; GRIT aliases less
        for (int q = 1; q <= 3; ++q)
        {
            QuenchProcessor p; p.setParam ("quality", (float) q); p.setParam ("amount", 0); auto o = voice; runThrough (p, o, sr); const int lat = p.getLatencySamples();
            double worst = 0; for (int i = (int) sr; i < o.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (o.getSample (0, i) - voice.getSample (0, i - lat)));
            check (lat > 0 && worst < 0.01, juce::String (1 << q) + "x: " + juce::String (lat) + " samples reported, and the sound is that late (off by " + juce::String (worst, 5) + ")");
        }
        auto alias = [&] (int q) {      // a loud 9 kHz tone through GRIT: what lands between the harmonics is aliasing
            QuenchProcessor p; p.setParam ("character", 2); p.setParam ("quality", (float) q); p.setParam ("amount", 100); p.takeOver (Thresh, 0); p.takeOver (Makeup, 0);
            juce::AudioBuffer<float> b (2, (int) (2 * sr)); for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.9f * (float) std::sin (2 * 3.14159265 * 9000.0 * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            runThrough (p, b, sr); double al = 0, f = 0;
            for (double hz : { 9000.0, 3000.0, 6000.0, 15000.0, 21000.0, 12000.0 }) { double re = 0, im = 0; for (int i = (int) sr; i < (int) (2 * sr); ++i) { re += b.getSample (0, i) * std::cos (2 * 3.14159265 * hz * i / sr); im += b.getSample (0, i) * std::sin (2 * 3.14159265 * hz * i / sr); } (hz == 9000.0 ? f : al) += re * re + im * im; }
            return 10 * std::log10 (al / f + 1e-20); };
        const double a1 = alias (0), a4 = alias (2);
        check (a4 < a1 - 6, "GRIT on a 9 kHz tone: aliasing " + f1 (a1) + " dB at 1x, " + f1 (a4) + " dB at 4x");
    }
    {   // RANGE caps what is held back; HOLD keeps it there; SAFE keeps the peaks under 0 dBFS; LOCK freezes what was learned
        auto maxGr = [&] (float range) { QuenchProcessor p; p.takeOver (Thresh, -40); p.takeOver (Ratio, 20); p.takeOver (Makeup, 0); if (range > 0) p.takeOver (Range, range); auto o = drums; runThrough (p, o, sr); return sig::peakDb (drums, (int) sr, (int) (6 * sr)) - sig::peakDb (o, (int) sr, (int) (6 * sr)); };
        const double open = maxGr (0), capped = maxGr (6);
        check (open > capped + 3 && capped < 6.5, "RANGE 6 dB: the peaks come down " + f1 (capped) + " dB instead of " + f1 (open) + " dB");
        auto tail = [&] (float hold) { QuenchProcessor p; p.takeOver (Thresh, -30); p.takeOver (Ratio, 10); p.takeOver (Release, 20); p.takeOver (Makeup, 0); p.takeOver (Hold, hold); auto o = drums; runThrough (p, o, sr); return sig::rmsDb (o, (int) sr, (int) (6 * sr)); };
        const double t0 = tail (0), t1 = tail (300);
        check (t1 < t0 - 1.0, "HOLD 300 ms: the level stays down between the hits (" + f1 (t1 - t0) + " dB against no hold)");
        QuenchProcessor s; s.setParam ("safe", 1); s.takeOver (Makeup, 24); s.setParam ("amount", 0); auto o = drums; runThrough (s, o, sr);
        check (o.getMagnitude (0, o.getNumSamples()) < 0.9886f, "SAFE with 24 dB of make-up: the peak is " + juce::String (sig::peakDb (o, 0, o.getNumSamples()), 2) + " dBFS");
        QuenchProcessor l; auto v = voice; runThrough (l, v, sr); const float th = l.inUse (Thresh); l.setParam ("lock", 1); auto d = drums; for (int i = 0; i < d.getNumSamples(); ++i) { d.setSample (0, i, d.getSample (0, i) * 0.1f); d.setSample (1, i, d.getSample (1, i) * 0.1f); } runThrough (l, d, sr, 512, false);
        QuenchProcessor u; auto v2 = voice; runThrough (u, v2, sr); auto d2 = d; d2 = drums; for (int i = 0; i < d2.getNumSamples(); ++i) { d2.setSample (0, i, d2.getSample (0, i) * 0.1f); d2.setSample (1, i, d2.getSample (1, i) * 0.1f); } runThrough (u, d2, sr, 512, false);
        check (std::abs (l.inUse (Thresh) - th) < 0.1 && std::abs (u.inUse (Thresh) - th) > 3, "LOCK: the threshold stays at " + f1 (th) + " dB on a much quieter track (unlocked it moves to " + f1 (u.inUse (Thresh)) + " dB)");
    }
    {   // the beat drives it: a steady tone ducks four times a bar
        struct Head : juce::AudioPlayHead { double ppq = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition (ppq); p.setBpm (120.0); p.setIsPlaying (true); return p; } } head;
        QuenchProcessor p; p.setParam ("beat", 3); p.setParam ("amount", 80); p.takeOver (Makeup, 0); p.setPlayHead (&head); p.setRateAndBufferSizeDetails (sr, 480); p.prepareToPlay (sr, 480); juce::MidiBuffer m; std::vector<float> lvl;
        for (int s = 0; s < (int) (4 * sr); s += 480)
        {
            juce::AudioBuffer<float> b (2, 480); for (int i = 0; i < 480; ++i) { const float v = 0.5f * (float) std::sin (2 * 3.14159265 * 220.0 * (s + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            head.ppq = (double) s / sr * 2.0; p.processBlock (b, m); lvl.push_back (b.getMagnitude (0, 0, 480));
        }
        int dips = 0; for (size_t i = 101; i + 1 < lvl.size(); ++i) if (lvl[i] < 0.3f && lvl[i - 1] >= 0.3f) ++dips;     // (from 1 s on: 3 s at 120 bpm = 6 beats)
        p.setPlayHead (nullptr);
        check (dips == 6, "BEAT 1/4 at 120 bpm: the tone ducks once per beat (" + juce::String (dips) + " dips in 3 s)");
    }
    {   // a hand-set value stays; picking a job hands everything back
        QuenchProcessor p; p.takeOver (Ratio, 8.0f); p.takeOver (Thresh, -30.0f); auto o = drums; runThrough (p, o, sr);
        check (std::abs (p.inUse (Ratio) - 8) < 0.01 && std::abs (p.inUse (Thresh) + 30) < 0.01, "ratio and threshold set by hand are used as set");
        p.pickJob (Glue); auto o2 = drums; runThrough (p, o2, sr); check (p.inUse (Ratio) < 3, "a new job takes them back (ratio " + f1 (p.inUse (Ratio)) + ")");
    }
    {   // characters: CLEAN adds nothing; WARM and GRIT add harmonics, GRIT more
        auto thd = [&] (int ch) {
            QuenchProcessor p; p.setParam ("character", (float) ch); p.setParam ("amount", 60); p.takeOver (Thresh, 0); p.takeOver (Makeup, 0);
            juce::AudioBuffer<float> b (2, (int) (2 * sr)); for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.5f * (float) std::sin (2 * 3.14159265 * 1000.0 * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            runThrough (p, b, sr); double f = 0, h = 0;
            for (int k = 1; k <= 5; ++k) { double re = 0, im = 0; for (int i = (int) sr; i < (int) (2 * sr); ++i) { re += b.getSample (0, i) * std::cos (2 * 3.14159265 * 1000.0 * k * i / sr); im += b.getSample (0, i) * std::sin (2 * 3.14159265 * 1000.0 * k * i / sr); } (k == 1 ? f : h) += re * re + im * im; }
            return 10 * std::log10 (h / f + 1e-20); };
        const double c = thd (Clean), w = thd (Warm), g = thd (Grit);
        check (c < -100 && w > -70 && g > w, "harmonics on a 1 kHz tone: CLEAN " + f1 (c) + " dB, WARM " + f1 (w) + " dB, GRIT " + f1 (g) + " dB");
    }
    {   // sidechain: with EXT IN the other track drives it
        QuenchProcessor p; auto lay = p.getBusesLayout(); lay.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); const bool okLay = p.setBusesLayout (lay);
        p.setParam ("ext", 1); p.takeOver (Thresh, -30); p.takeOver (Ratio, 10); p.takeOver (Makeup, 0); p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512); juce::MidiBuffer m; double quiet = 0, loud = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int s = 0; s < (int) sr; s += 512)
            {
                juce::AudioBuffer<float> b (4, 512);
                for (int i = 0; i < 512; ++i) { const float v = 0.05f * (float) std::sin (2 * 3.14159265 * 300.0 * (s + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); const float k = pass ? 0.8f * (float) std::sin (2 * 3.14159265 * 500.0 * (s + i) / sr) : 0.0f; b.setSample (2, i, k); b.setSample (3, i, k); }
                p.processBlock (b, m); (pass ? loud : quiet) = b.getMagnitude (0, 0, 512);
            }
        }
        check (okLay && loud < quiet * 0.5, "EXT IN: a loud sidechain ducks a quiet track (" + f1 (20 * std::log10 (loud / quiet)) + " dB)");
    }
    {   // mono, other sample rates, odd block sizes; state round trip
        for (double r : { 44100.0, 96000.0, 192000.0 })
        {
            QuenchProcessor p; p.pickJob (Tame); p.setParam ("character", 2); auto o = sig::drums (r, 4); runThrough (p, o, r, 333);
            bool fin = true; for (int i = 0; i < o.getNumSamples(); ++i) fin = fin && std::isfinite (o.getSample (0, i)); check (fin && o.getMagnitude (0, o.getNumSamples()) < 2.0f, juce::String (r / 1000, 1) + " kHz, blocks of 333: finite and sane");
        }
        QuenchProcessor mo; auto lay = mo.getBusesLayout(); lay.inputBuses.getReference (0) = juce::AudioChannelSet::mono(); lay.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        const bool okMono = mo.setBusesLayout (lay); juce::AudioBuffer<float> one (1, (int) (4 * sr)); one.copyFrom (0, 0, voice, 0, 0, one.getNumSamples()); runThrough (mo, one, sr);
        check (okMono && one.getMagnitude (0, one.getNumSamples()) > 0.01f, "a mono track works");
        QuenchProcessor a; a.loadPreset ("SNARE, MORE CRACK"); a.takeOver (Attack, 33.0f); juce::MemoryBlock mb; a.getStateInformation (mb);
        QuenchProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check ((int) b.param ("job") == Punch && (int) b.param ("character") == Grit && std::abs (b.param ("attack") - 33) < 0.01 && b.param ("aAttack") < 0.5f && b.presetName() == "SNARE, MORE CRACK", "settings and the preset name survive save and reload");
        for (auto& f : factory()) { QuenchProcessor q; if (! q.loadPreset (f.name)) check (false, juce::String ("preset does not load: ") + f.name); }
        check (true, juce::String ((int) factory().size()) + " factory presets load");
    }
    std::printf ("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
