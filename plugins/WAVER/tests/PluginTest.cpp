// WAVER as a host sees it: every effect measured, the guards, the song lock, presets, state, robustness and the window.
#include "Feed.h"
#include <cstdio>

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; std::fflush (stdout); }
constexpr double SR = 48000;

// a fresh WAVER with the guards off unless asked, at 48 kHz, playing from ppq 0
struct Rig
{
    WaverProcessor p; FakeHead h;
    explicit Rig (std::initializer_list<std::pair<const char*, float>> set, bool guards = false)
    {
        p.setPlayHead (&h); p.prepareToPlay (SR, 512);
        if (! guards) for (auto id : { "lowGuard", "monoGuard", "peakGuard", "duck" }) p.setParam (id, 0);
        for (auto& kv : set) p.setParam (kv.first, kv.second);
    }
};
// a sine's level through WAVER (the last half second)
static double sineGain (std::initializer_list<std::pair<const char*, float>> set, double hz)
{
    Rig r (set); auto L = sine (hz, (int) SR * 2, 0.3f), R = L; run (r.p, r.h, L, R);
    return db (rms (L, (size_t) SR * 3 / 2, (size_t) SR * 2) / (0.3 / std::sqrt (2.0)));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    {   // MIX 0: the input back, sample for sample, on every effect (guards on)
        bool all = true; juce::String bad;
        for (int t = 0; t < waver::kTypes; ++t)
        {
            Rig r ({ { "type", (float) t }, { "mix", 0 }, { "hyperMix", 0 }, { "dimMix", 0 }, { "depth", 100 }, { "width", 100 },
                     { "bOn", 1 }, { "b_type", (float) ((t + 2) % waver::kTypes) }, { "b_mix", 0 }, { "b_hyperMix", 0 }, { "b_dimMix", 0 }, { "b_depth", 100 } }, true);
            auto x = noise ((int) SR, 0.4f, 3); auto L = x, R = noise ((int) SR, 0.4f, 4); auto R0 = R; run (r.p, r.h, L, R);
            bool same = true; for (size_t i = 0; i < x.size(); ++i) same = same && L[i] == x[i] && R[i] == R0[i];
            if (! same) { all = false; bad << t << " "; }
        }
        check (all, "MIX 0 (both mixes 0 on HYPER / DIM), with a second effect also at MIX 0: the input back bit for bit, every effect, guards on " + bad);
    }
    {   // CHORUS: the voices sit at DELAY and DELAY + SPREAD (DEPTH 0, CLEAN, two voices, left and right)
        Rig r ({ { "type", 0 }, { "chStyle", 3 }, { "voices", 2 }, { "delay", 10 }, { "spread", 4 }, { "depth", 0 }, { "width", 100 }, { "mix", 100 }, { "toneHz", 20000 } });
        std::vector<float> L ((size_t) SR / 10, 0.0f), R = L; L[100] = R[100] = 1; run (r.p, r.h, L, R);
        auto peakAt = [] (const std::vector<float>& x) { size_t k = 0; for (size_t i = 0; i < x.size(); ++i) if (std::abs (x[i]) > std::abs (x[k])) k = i; return (double) (k - 100) / SR * 1000; };
        const double a = peakAt (L), b = peakAt (R);
        check (std::abs (a - 10) < 0.1 && std::abs (b - 14) < 0.1, "CHORUS: the left voice at " + juce::String (a, 2) + " ms (DELAY 10), the right at " + juce::String (b, 2) + " ms (+ SPREAD 4)");
    }
    {   // FLANGER: DEPTH 0, delay 2 ms: a comb with its first notch at 250 Hz, full at 500 Hz
        const std::initializer_list<std::pair<const char*, float>> fl { { "type", 2 }, { "flStyle", 3 }, { "depth", 0 }, { "flDelay", 2 }, { "flFeedback", 0 }, { "mix", 100 }, { "toneHz", 20000 } };
        const double n = sineGain (fl, 250), f = sineGain (fl, 500);
        check (n < -25 && std::abs (f) < 0.5, "FLANGER: delay 2 ms makes a notch at 250 Hz (" + juce::String (n, 1) + " dB) and passes 500 Hz (" + juce::String (f, 2) + " dB)");
        const double fb = sineGain ({ { "type", 2 }, { "flStyle", 3 }, { "depth", 0 }, { "flDelay", 2 }, { "flFeedback", 80 }, { "mix", 100 }, { "toneHz", 20000 } }, 500);
        check (fb > f + 3, "FLANGER: FEEDBACK + rings at the comb's peaks (500 Hz " + juce::String (fb, 1) + " dB, against " + juce::String (f, 1) + " without)");
    }
    {   // CLASSIC PHASER (the default style): DEPTH 0, FREQ 600, 8 stages, MIX 50 %: the measured reference's notch and bump
        const std::initializer_list<std::pair<const char*, float>> c { { "type", 3 }, { "depth", 0 }, { "mix", 50 }, { "lowGuard", 0 }, { "monoGuard", 0 }, { "peakGuard", 0 } };
        const double n = sineGain (c, 754), pk = sineGain (c, 1124);
        check (std::abs (n + 11.8) < 0.6 && std::abs (pk - 2.16) < 0.3, "CLASSIC PHASER at DEPTH 0: the notch at 754 Hz " + juce::String (n, 2) + " dB (reference -11.8), the bump at 1124 Hz " + juce::String (pk, 2) + " dB (reference +2.16)");
    }
    {   // PHASER: DEPTH 0, two stages at 1 kHz: one notch, at 1 kHz
        const std::initializer_list<std::pair<const char*, float>> ph { { "type", 3 }, { "phStyle", 1 }, { "depth", 0 }, { "phFreq", 1000 }, { "stages", 0 }, { "phFeedback", 0 }, { "mix", 100 } };
        const double n = sineGain (ph, 1000), lo = sineGain (ph, 100), hi = sineGain (ph, 10000);
        check (n < -25 && lo > -1 && hi > -1, "PHASER: 2 stages at FREQ 1 kHz: a notch at 1 kHz (" + juce::String (n, 1) + " dB), 100 Hz " + juce::String (lo, 2) + " dB, 10 kHz " + juce::String (hi, 2) + " dB");
        const double six = sineGain ({ { "type", 3 }, { "phStyle", 1 }, { "depth", 0 }, { "phFreq", 1000 }, { "stages", 2 }, { "phFeedback", 0 }, { "mix", 100 } }, 1000 * std::tan (juce::MathConstants<double>::pi / 12) );
        check (six < -20, "PHASER: 6 stages put the first notch where the all-passes reach 180 degrees (" + juce::String (six, 1) + " dB at " + juce::String (1000 * std::tan (juce::MathConstants<double>::pi / 12), 0) + " Hz)");
    }
    {   // the second effect plays after the first: a flanger in slot 2 makes its notch; with slot 2 off, no notch
        const double on = sineGain ({ { "type", 0 }, { "mix", 0 }, { "bOn", 1 }, { "b_type", 2 }, { "b_flStyle", 3 }, { "b_depth", 0 }, { "b_flDelay", 2 }, { "b_flFeedback", 0 }, { "b_mix", 100 }, { "b_toneHz", 20000 } }, 250);
        const double off = sineGain ({ { "type", 0 }, { "mix", 0 }, { "bOn", 0 }, { "b_type", 2 }, { "b_flStyle", 3 }, { "b_depth", 0 }, { "b_flDelay", 2 }, { "b_flFeedback", 0 }, { "b_mix", 100 } }, 250);
        check (on < -25 && std::abs (off) < 0.1, "SECOND EFFECT: a flanger in slot 2 notches 250 Hz (" + juce::String (on, 1) + " dB); with slot 2 off the sound is untouched (" + juce::String (off, 2) + " dB)");
        // in series: a phaser at 1 kHz after a flanger at 250 Hz takes out both
        const std::initializer_list<std::pair<const char*, float>> both { { "type", 2 }, { "flStyle", 3 }, { "depth", 0 }, { "flDelay", 2 }, { "flFeedback", 0 }, { "mix", 100 }, { "toneHz", 20000 },
                                                                          { "bOn", 1 }, { "b_type", 3 }, { "b_phStyle", 1 }, { "b_depth", 0 }, { "b_phFreq", 1000 }, { "b_stages", 0 }, { "b_phFeedback", 0 }, { "b_mix", 100 } };
        const double n1 = sineGain (both, 250), n2 = sineGain (both, 1000);
        check (n1 < -25 && n2 < -25, "the two slots in series: the flanger's notch at 250 Hz (" + juce::String (n1, 1) + " dB) and the phaser's at 1 kHz (" + juce::String (n2, 1) + " dB)");
    }
    {   // RANDOM LFO: each chorus voice wanders on its own
        Rig r ({ { "type", 0 }, { "chStyle", 3 }, { "voices", 2 }, { "spread", 0 }, { "depth", 100 }, { "mix", 100 }, { "lfoShape", 2 }, { "div", 8 } });
        juce::MidiBuffer m; double lo = 1e9, hi = -1e9; juce::Random rnd (1);
        for (int b = 0; b < 400; ++b)
        {
            juce::AudioBuffer<float> buf (2, 512); for (int k = 0; k < 512; ++k) { const float v = 0.2f * (rnd.nextFloat() * 2 - 1); buf.setSample (0, k, v); buf.setSample (1, k, v); }
            r.p.processBlock (buf, m); r.h.ppq += 512 / SR * 2;
            const double d = r.p.engine.units[0].meters.sweepL.load() - r.p.engine.units[0].meters.sweepR.load(); lo = std::min (lo, d); hi = std::max (hi, d);
        }
        check (hi - lo > 1.0, "RANDOM LFO: the two voices wander apart (their delays differ by up to " + juce::String (hi - lo, 2) + " ms, with SPREAD 0)");
    }
    {   // TREM / PAN: TREMOLO 1/4, DEPTH 100, locked to the song: full on the quarter's first half-peak, silent at its trough
        Rig r ({ { "type", 4 }, { "tremMode", 0 }, { "tremShape", 0 }, { "depth", 100 }, { "width", 0 }, { "mix", 100 }, { "smooth", 0 }, { "sync", 1 }, { "div", 5 } });
        auto L = sine (1000, (int) SR * 2, 0.3f), R = L; run (r.p, r.h, L, R);
        auto lvl = [&] (double ppq) { const size_t c = (size_t) (ppq / 2 * SR); return db (rms (L, c - 120, c + 120) / (0.3 / std::sqrt (2.0))); };
        const double peak = lvl (1.25), trough = lvl (1.75);
        check (peak > -0.5 && trough < -30, "TREMOLO 1/4 at 120 BPM: full at beat 2.25 (" + juce::String (peak, 2) + " dB), gone at beat 2.75 (" + juce::String (trough, 1) + " dB)");
        Rig q ({ { "type", 4 }, { "tremMode", 1 }, { "depth", 100 }, { "width", 100 }, { "mix", 100 }, { "smooth", 0 }, { "sync", 1 }, { "div", 5 } });
        auto L2 = sine (1000, (int) SR * 2, 0.3f), R2 = L2; run (q.p, q.h, L2, R2);
        const size_t c = (size_t) (1.25 / 2 * SR); const double l = db (rms (L2, c - 120, c + 120)), rr = db (rms (R2, c - 120, c + 120));
        check (rr - l > 30, "AUTO-PAN: on the quarter's peak the sound is on the right (" + juce::String (rr - l, 1) + " dB more than left)");
    }
    {   // the song lock: two playbacks from different places give the same sound at the same place in the song
        auto play = [] (double startPpq)
        {
            Rig r ({ { "type", 0 }, { "chStyle", 3 }, { "depth", 80 }, { "mix", 100 }, { "sync", 1 }, { "div", 3 } });
            r.h.ppq = startPpq;
            const int skip = (int) (startPpq / 2 * SR); auto all = noise ((int) SR * 4, 0.3f, 9);
            std::vector<float> L (all.begin() + skip, all.end()), R = L; run (r.p, r.h, L, R); return L;
        };
        auto a = play (0), b = play (2);                          // b starts a second (2 beats) later
        double worst = 0; for (size_t i = (size_t) SR * 2; i < (size_t) SR * 3; ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i - (size_t) SR]));
        check (worst < 1e-4, "RATE locked to the song: playing from bar 1 or from beat 3 gives the same sound at the same place (largest difference " + juce::String (db (worst), 0) + " dBFS)");
    }
    {   // LOW GUARD: 60 Hz goes round the effect untouched; without it the chorus changes it
        auto diff = [] (bool guard)
        {
            Rig r ({ { "type", 0 }, { "depth", 100 }, { "width", 100 }, { "mix", 100 }, { "lowGuard", guard ? 1.0f : 0.0f } });
            auto x = sine (60, (int) SR * 2, 0.5f); auto L = x, R = x; run (r.p, r.h, L, R);
            std::vector<float> d (x.size()); for (size_t i = 0; i < x.size(); ++i) d[i] = std::max (std::abs (L[i] - x[i]), std::abs (R[i] - x[i]));
            return db (rms (d, (size_t) SR, (size_t) SR * 2) / 0.5);
        };
        const double on = diff (true), off = diff (false);
        check (on < -30 && off > -15, "LOW GUARD: a 60 Hz bass comes out as it went in (" + juce::String (on, 1) + " dB of change, against " + juce::String (off, 1) + " dB without)");
    }
    {   // MONO GUARD: a wide chorus on a mono sound loses at most the limit in mono
        auto loss = [] (bool guard)
        {
            Rig r ({ { "type", 0 }, { "voices", 4 }, { "depth", 100 }, { "width", 100 }, { "mix", 100 }, { "monoGuard", guard ? 1.0f : 0.0f }, { "monoLimit", 1.5f } });
            auto x = saws ((int) SR * 4, 2); auto L = x, R = x; run (r.p, r.h, L, R);
            double m = 0, s = 0; for (size_t i = (size_t) SR * 2; i < x.size(); ++i) { const double mm = 0.5 * (L[i] + R[i]); m += mm * mm; s += 0.5 * ((double) L[i] * L[i] + (double) R[i] * R[i]); }
            return 10 * std::log10 (m / s);
        };
        const double on = loss (true), off = loss (false);
        check (-on > 1.5 - 0.6 && -on < 1.5 + 0.3 && off < on - 0.5, "MONO GUARD at 1.5 dB: a wide chorus loses " + juce::String (-on, 2) + " dB in mono, close to the limit (" + juce::String (-off, 2) + " dB without the guard)");
    }
    {   // PEAK GUARD: a ringing flanger's peaks stay at the input's
        auto peaks = [] (bool guard)
        {
            Rig r ({ { "type", 2 }, { "flStyle", 3 }, { "depth", 50 }, { "flFeedback", 95 }, { "mix", 100 }, { "peakGuard", guard ? 1.0f : 0.0f } });
            auto x = saws ((int) SR * 3, 5); auto L = x, R = x; run (r.p, r.h, L, R);
            double pi = 0, po = 0; for (size_t i = 0; i < x.size(); ++i) { pi = std::max (pi, (double) std::abs (x[i])); po = std::max (po, (double) std::max (std::abs (L[i]), std::abs (R[i]))); }
            return db (po / pi);
        };
        const double on = peaks (true), off = peaks (false);
        check (on <= 0.01 && off > 1, "PEAK GUARD: a flanger at +95 % feedback peaks " + juce::String (on, 2) + " dB against the input (" + juce::String (off, 1) + " dB without)");
    }
    {   // DUCK ON HITS: the added sound steps back while a hit passes
        auto added = [] (bool duck, double& atHit, double& between)
        {
            Rig r ({ { "type", 0 }, { "depth", 60 }, { "mix", 50 }, { "duck", duck ? 1.0f : 0.0f }, { "duckAmount", 100 }, { "duckReturn", 80 } });
            const int n = (int) SR * 2; auto x = sine (440, n, 0.1f);
            for (int k = 0; k < 4; ++k) { const int s = (int) (SR * (0.25 + 0.5 * k)); for (int i = 0; i < 2400; ++i) x[(size_t) (s + i)] += 0.8f * std::exp (-i / 400.0f) * (float) std::sin (i * 0.3); }
            auto L = x, R = x; run (r.p, r.h, L, R);
            std::vector<float> d (x.size()); for (size_t i = 0; i < x.size(); ++i) d[i] = L[i] - x[i];
            atHit = between = 0;
            for (int k = 1; k < 4; ++k) { const size_t s = (size_t) (SR * (0.25 + 0.5 * k)); atHit += rms (d, s, s + 1200); between += rms (d, s + 9600, s + 14400); }
        };
        double h1, b1, h0, b0; added (true, h1, b1); added (false, h0, b0);
        const double drop = db (h1 / h0), keep = db (b1 / b0);
        check (drop < -6 && std::abs (keep) < 1.5, "DUCK ON HITS: the added sound " + juce::String (drop, 1) + " dB on the hits, " + juce::String (keep, 2) + " dB between them");
    }
    {   // a depth moved while playing glides (no step at the block edge)
        Rig r ({ { "type", 4 }, { "tremMode", 0 }, { "depth", 0 }, { "mix", 100 }, { "smooth", 0 } });
        auto L = sine (1000, (int) SR, 0.3f), R = L; std::vector<float> L1 (L.begin(), L.begin() + 24000), R1 = L1, L2 (L.begin() + 24000, L.end()), R2 = L2;
        run (r.p, r.h, L1, R1); r.p.setParam ("depth", 100); run (r.p, r.h, L2, R2);
        double jump = 0; for (size_t i = 1; i < 480; ++i) jump = std::max (jump, (double) std::abs (std::abs (L2[i]) - std::abs (L2[i - 1])));
        check (jump < 0.05, "DEPTH moved while playing glides over about 20 ms (largest step " + juce::String (jump, 4) + ")");
    }
    {   // presets: each one sets its effect, and every one plays finite and not silent
        WaverProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (SR, 512);
        bool ok = true; juce::String bad;
        for (int i = 0; i < waver::kNumPresets; ++i)
        {
            p.applyPreset (i); int t = 0; for (auto& kv : waver::kPresets[i].set) if (juce::String (kv.first) == "type") t = (int) kv.second;
            auto L = saws ((int) SR, i), R = L; run (p, h, L, R);
            bool fin = true; for (float v : L) fin = fin && std::isfinite (v);
            bool two = false; for (auto& kv : waver::kPresets[i].set) if (juce::String (kv.first) == "bOn") two = kv.second > 0.5f;
            if (! fin || juce::roundToInt (p.param ("type")) != t || rms (L, 0, L.size()) < 1e-3 || (p.param ("bOn") > 0.5f) != two) { ok = false; bad << waver::kPresets[i].name << "  "; }
        }
        check (ok, "all " + juce::String (waver::kNumPresets) + " presets set their effect (and slot 2 on or off) and play: finite, not silent " + bad);
        p.applyPreset (3); p.setParam ("depth", 77); juce::MemoryBlock st; p.getStateInformation (st);
        WaverProcessor q; q.setStateInformation (st.getData(), (int) st.getSize());
        check (std::abs (q.param ("depth") - 77) < 0.01f && q.presetIndex() == 3, "the project keeps the settings and the preset");
        p.switchAB(); p.setParam ("depth", 10); p.switchAB();
        check (std::abs (p.param ("depth") - 77) < 0.01f, "A / B: back to A gives A's settings");
    }
    {   // user presets
        WaverProcessor p; p.setParam ("type", 2); p.setParam ("flFeedback", -42);
        const bool saved = p.saveUser ("zz test preset"); WaverProcessor q; const bool loaded = q.loadUser ("ZZ TEST PRESET");
        check (saved && loaded && juce::roundToInt (q.param ("type")) == 2 && std::abs (q.param ("flFeedback") + 42) < 0.1f, "a user preset is saved and loaded (Documents/Noise Division/WAVER/Presets)");
        check (std::abs (q.presetValue ("flFeedback") + 42) < 0.1f, "Ctrl / Cmd-click goes back to the user preset's value");
        q.deleteUser ("ZZ TEST PRESET");
    }
    {   // back from bypass: no old echo of a ringing flanger
        auto tail = [] (bool bypassed)
        {
            Rig r ({ { "type", 2 }, { "flStyle", 1 }, { "flDelay", 2 }, { "lfoShape", 0 }, { "flFeedback", 95 }, { "mix", 100 } });      // (JET: a longer, slower-dying ring than CLASSIC)
            juce::MidiBuffer m; double e = 0; juce::Random rnd (5);
            for (int i = 0; i < 300; ++i)
            {
                juce::AudioBuffer<float> b (2, 512); for (int k = 0; k < 512; ++k) { const float v = i < 100 ? 0.3f * (rnd.nextFloat() * 2 - 1) : 0.0f; b.setSample (0, k, v); b.setSample (1, k, v); }
                if (bypassed && i >= 100 && i < 110) r.p.processBlockBypassed (b, m); else r.p.processBlock (b, m);
                if (i >= 110 && i < 130) for (int k = 0; k < 512; ++k) e += (double) b.getSample (0, k) * b.getSample (0, k);
            }
            return 10 * std::log10 (std::max (1e-20, e / (20 * 512)));
        };
        const double on = tail (false), back = tail (true);
        check (back < -100 && on > -80, "back from bypass: the flanger's old ringing is gone (" + juce::String (back, 0) + " dB, " + juce::String (on, 0) + " dB had it not been bypassed)");
    }
    {   // robustness: random settings, odd sample rates and block sizes, NaN and huge input
        bool finite = true; juce::Random rnd (17);
        for (double sr : { 22050.0, 44100.0, 96000.0, 192000.0 })
            for (int bs : { 1, 7, 512, 4096 })
            {
                WaverProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, bs); juce::MidiBuffer m;
                const int blocks = juce::jmax (4, (int) (sr * 0.5) / bs);
                for (int b = 0; b < blocks; ++b)
                {
                    if (b % 3 == 0) for (auto& id : WaverProcessor::soundIds()) if (rnd.nextInt (4) == 0) if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (rnd.nextFloat());
                    if (b % 7 == 0) h.give = rnd.nextBool(); if (b % 11 == 0) h.playing = rnd.nextBool(); if (b % 13 == 0) h.ppq = rnd.nextDouble() * 1000; h.bpm = 40 + rnd.nextInt (200);
                    juce::AudioBuffer<float> buf (2, bs);
                    for (int k = 0; k < bs; ++k) { float v = (rnd.nextFloat() * 2 - 1) * (b % 17 == 5 ? 1000.0f : 0.5f); if (b % 19 == 3 && k == 0) v = std::numeric_limits<float>::quiet_NaN(); buf.setSample (0, k, v); buf.setSample (1, k, -v); }
                    p.processBlock (buf, m);
                    for (int c = 0; c < 2; ++c) for (int k = 0; k < bs; ++k) finite = finite && std::isfinite (buf.getSample (c, k));
                    if (h.playing) h.ppq += bs / sr * h.bpm / 60.0;
                }
            }
        check (finite, "random settings at 22 to 192 kHz in blocks of 1 to 4096, with NaN, +60 dB and transport jumps: every output sample finite");
    }
    {   // mono track
        WaverProcessor p; FakeHead h; p.setPlayHead (&h);
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::mono()); l.outputBuses.add (juce::AudioChannelSet::mono());
        const bool ok = p.setBusesLayout (l); p.prepareToPlay (SR, 512); p.setParam ("type", 2); p.setParam ("mix", 100);
        juce::AudioBuffer<float> b (1, 512); juce::MidiBuffer m; bool fin = true;
        for (int i = 0; i < 200; ++i) { for (int k = 0; k < 512; ++k) b.setSample (0, k, 0.3f * std::sin (k * 0.05f)); p.processBlock (b, m); for (int k = 0; k < 512; ++k) fin = fin && std::isfinite (b.getSample (0, k)); }
        check (ok && fin, "a mono track is accepted and plays");
    }
    {   // the window: opens, every control clicked, the drawer opens and closes, a value typed, every tab
        WaverProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); pump (100);
        auto* ui = dynamic_cast<wui::WaverUI*> (ed->getChildComponent (0));
        check (ui != nullptr && ed->getWidth() == 1080, "the window opens at 90 % (" + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()) + ")");
        if (ui != nullptr)
        {
            auto click = [&] (juce::Point<float> at, juce::ModifierKeys mods = {}, int clicks = 1)
            {
                juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 1.0f, 0, 0, 0, 0, ui, ui, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), clicks, false);
                if (clicks == 2) ui->mouseDoubleClick (e); else { ui->mouseDown (e); ui->mouseUp (e); }
            };
            const int h0 = ui->getHeight(); ui->setDrawer (true); pump (30); const int h1 = ui->getHeight(); ui->setDrawer (false); pump (30);
            check (h0 == 780 && h1 == 966 && ui->getHeight() == 780, "MORE opens the drawer: the window grows from 780 to 966 and back");
            for (int t = 0; t < waver::kTypes; ++t)
            {
                p.setParam ("type", (float) t); ui->setDrawer (t % 2 == 0); pump (20);
                for (auto& c : std::vector<wui::WaverUI::Ctl> (ui->controls())) if (c.label != "PRESET" && c.label != "UNDO") { click (c.r.getCentre()); pump (5); }
                p.setParam ("type", (float) t); pump (10);
            }
            check (true, "every control on every tab clicked, with the drawer open and closed: no crash");
            p.setParam ("bOn", 0); p.setPref ("editB", false); p.setParam ("type", 0); ui->setDrawer (false); pump (20);      // (the clicks above added slot 2)
            wui::WaverUI::Ctl depthKnob; for (auto& c : ui->controls()) if (c.id == "depth") depthKnob = c;
            click (depthKnob.r.getCentre(), {}, 2); pump (30);
            juce::TextEditor* te = nullptr; for (auto* k : ui->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (k)) te = t;
            if (te != nullptr) { te->setText ("63.5"); if (te->onReturnKey) te->onReturnKey(); pump (50); }
            check (te != nullptr && std::abs (p.param ("depth") - 63.5f) < 0.05f, "double-click a knob and type: DEPTH " + juce::String (p.param ("depth"), 1));
            p.applyPreset (5); p.setParam ("depth", 1); click (depthKnob.r.getCentre(), juce::ModifierKeys::commandModifier); pump (20);
            check (std::abs (p.param ("depth") - p.presetValue ("depth")) < 0.05f, "Ctrl / Cmd-click a knob: back to the preset's value");
            // SECOND EFFECT: add it, the window edits slot 2, a tab click changes slot 2 only
            p.applyPreset (0); pump (20);
            for (auto& c : ui->controls()) if (c.label == "ADD2") { click (c.r.getCentre()); break; }
            pump (20); const int t1 = juce::roundToInt (p.param ("type"));
            for (auto& c : ui->controls()) if (c.label == "PHASER") { click (c.r.getCentre()); break; }
            pump (20);
            check (p.param ("bOn") > 0.5f && juce::roundToInt (p.param ("b_type")) == waver::Phaser && juce::roundToInt (p.param ("type")) == t1,
                   "SECOND EFFECT: + ADD turns slot 2 on and the window edits it: PHASER goes to slot 2, slot 1 stays " + juce::String (t1));
            bool knobsB = false; for (auto& c : ui->controls()) if (c.knob && c.id.startsWith ("b_")) knobsB = true;
            for (auto& c : ui->controls()) if (c.label == "SLOT1") { click (c.r.getCentre()); break; }
            bool knobsA = true; for (auto& c : ui->controls()) if (c.knob && c.id.startsWith ("b_")) knobsA = false;
            for (auto& c : ui->controls()) if (c.label == "REMOVE2") { click (c.r.getCentre()); break; }
            check (knobsB && knobsA && p.param ("bOn") < 0.5f, "the knobs follow the slot being edited, and the x takes slot 2 away");
            juce::Random rr (3);
            for (int i = 0; i < 800; ++i) { juce::Point<float> at (rr.nextFloat() * 1200, rr.nextFloat() * 780); if (juce::Rectangle<float> (560, 26, 312, 52).contains (at)) continue; click (at);      // (not the preset menu: a menu window needs a real display)
                if (i % 50 == 0) { auto L = saws (2048, i), R = L; run (p, h, L, R); pump (5); } }
            check (true, "800 clicks anywhere with the sound running: no crash");
        }
    }

    std::printf (fails == 0 ? "\nALL OK\n" : "\n%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
