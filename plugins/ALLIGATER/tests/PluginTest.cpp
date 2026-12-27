// ALLIGATER as a host sees it: measurements of each lane and feature. Prints one line per check; "ALL OK" at the end.
#include "Feed.h"
#include <cstdio>

static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0)
{
    std::printf ("%s %s  (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
    if (! ok) ++fails;
}

struct Rig
{
    AlligaterProcessor p; FakeHead h;
    Rig (int preset = 0) { p.setPlayHead (&h); p.prepareToPlay (48000, 512); p.applyPreset (preset); h.ppq = 0; }
    void set (const char* id, float v) { p.setParam (id, v); }
    void only (int band, int lane) { for (int b = 0; b < ag::kBands; ++b) for (int l = 0; l < ag::kLanes; ++l) if (ag::laneInBand (b, l)) set (AlligaterProcessor::onId (b, l).toRawUTF8(), b == band && l == lane ? 1.0f : 0.0f); }
    void curve (int band, int lane, const ag::Shape& s, int pattern = 0) { p.setCurve (ag::slotOf (pattern, band, lane), s); }
    void go (std::vector<float>& L, std::vector<float>& R, const std::vector<float>* sc = nullptr, juce::MidiBuffer* m = nullptr) { run (p, h, L, R, 512, 48000, sc, m); }
};
static int firstAbove (const std::vector<float>& x, size_t from, float th) { for (size_t i = from; i < x.size(); ++i) if (std::abs (x[i]) > th) return (int) i; return -1; }
static int presetNamed (const char* n) { const auto& l = ag::presets(); for (size_t i = 0; i < l.size(); ++i) if (juce::String (l[i].name) == n) return (int) i; return 0; }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int beat = 24000;     // samples per beat at 120 BPM, 48 kHz

    // ---- nothing on: the sound untouched, bit for bit
    {
        Rig r; r.only (-1, -1);
        auto L = noise (96000, 0.3f, 1), R = noise (96000, 0.3f, 2); const auto L0 = L, R0 = R;
        r.go (L, R);
        check (L == L0 && R == R0, "all lanes off: output identical to input");
        Rig m; m.set ("mix", 0);
        auto L2 = noise (96000, 0.3f, 3), R2 = noise (96000, 0.3f, 4); const auto L20 = L2;
        m.go (L2, R2);
        check (L2 == L20, "MIX 0: output identical to input");
    }
    // ---- GATE: INIT is a 1/16 gate, open for 70 % of each step, fully closed between
    {
        Rig r; auto L = sine (1000, beat * 2, 0.5f), R = L; r.go (L, R);
        const double open = db (rms (L, 1500, 3800)), closed = db (rms (L, 4600, 5700));
        check (std::abs (open - db (0.5 / std::sqrt (2))) < 0.5 && closed < -80, "GATE 1/16: open steps at full level, gaps silent", open, closed);
        Rig h; h.set ("gateDepth", 50); auto L2 = sine (1000, beat, 0.5f), R2 = L2; h.go (L2, R2);
        check (std::abs (db (rms (L2, 4600, 5700)) - db (rms (L2, 1500, 3800)) + 6.02) < 0.3, "GATE depth 50 %: gaps 6 dB down", db (rms (L2, 4600, 5700)) - db (rms (L2, 1500, 3800)));
    }
    // ---- SMOOTH: the curve through two lags, timed in beats (so the same rounding at any tempo)
    {
        auto riseTime = [&] (float smooth, double bpm)
        {
            Rig r; r.h.bpm = bpm; r.set ("sm_0_0", smooth); r.set ("clickMs", 0); r.set ("levelGuard", 0);
            const int spb = (int) (48000 * 60 / bpm);
            std::vector<float> L ((size_t) spb, 0.5f), R = L; r.go (L, R);
            const int a = firstAbove (L, (size_t) (spb / 4), 0.05f), b = firstAbove (L, (size_t) (spb / 4), 0.45f); return (b - a) / 48.0;
        };
        const double sharp = riseTime (0, 120), soft = riseTime (40, 120), slow = riseTime (40, 60);
        check (sharp < 0.6 && soft > 15 && soft < 60, "SMOOTH: 0 % gives a hard edge, 40 % a rounded one (10-90 % rise, ms at 120 BPM)", sharp, soft);
        check (std::abs (slow / soft - 2) < 0.15, "SMOOTH follows the tempo: at 60 BPM the same setting rounds twice as long", soft, slow);
        // on another lane, and only on the band it belongs to
        Rig f; f.only (0, ag::Filter); f.set ("filterType", 0); f.set ("levelGuard", 0); f.set ("sm_0_2", 100);
        f.curve (0, ag::Filter, ag::gates ({ 2 }, 0.25, 0.5, 0.0f, 8));
        auto L = noise (beat * 2, 0.3f, 7), R = L; f.go (L, R);
        Rig g2; g2.only (0, ag::Filter); g2.set ("filterType", 0); g2.set ("levelGuard", 0);
        g2.curve (0, ag::Filter, ag::gates ({ 2 }, 0.25, 0.5, 0.0f, 8));
        auto L2 = noise (beat * 2, 0.3f, 7), R2 = L2; g2.go (L2, R2);
        double diff = 0; for (size_t i = (size_t) beat; i < L.size(); ++i) diff = std::max (diff, (double) std::abs (L[i] - L2[i]));
        check (diff > 0.01 && std::isfinite (diff), "FILTER SMOOTH 100 %: the filter moves differently (smoother) than at 0 %", diff);
    }
    // ---- CLICK GUARD: even a hard gate edge takes at least the guard's time
    {
        Rig r; r.set ("levelGuard", 0); std::vector<float> L ((size_t) beat, 0.5f), R = L; r.go (L, R);
        double jump = 0; for (size_t i = 1; i < L.size(); ++i) jump = std::max (jump, (double) std::abs (L[i] - L[i - 1]));
        check (jump < 0.06, "CLICK GUARD 0.8 ms: the largest step of a gated DC is small", jump);
    }
    // ---- DUCK: a pump on each beat, -24 dB at the beat
    {
        Rig r (presetNamed ("PUMP 1/4")); r.set ("levelGuard", 0);
        auto L = sine (200, beat * 2, 0.5f), R = L; r.go (L, R);
        const double down = db (rms (L, (size_t) beat + 100, (size_t) beat + 600)), up = db (rms (L, (size_t) beat + 18000, (size_t) beat + 23000));
        check (down - up < -20 && up > -10, "DUCK: down on the beat, back up after", down, up);
    }
    // ---- DUCK from the sidechain: only after a kick
    {
        Rig r (presetNamed ("PUMP FROM KICK")); r.set ("levelGuard", 0);
        auto L = sine (300, beat * 2, 0.5f), R = L; std::vector<float> sc ((size_t) beat * 2, 0.0f);
        for (int i = 30000; i < 33000; ++i) sc[(size_t) i] = 0.8f * (float) std::sin (2 * 3.14159 * 60 * i / 48000.0) * (float) std::exp (-(i - 30000) / 1500.0);
        std::vector<float> sc2 = sc; sc2.resize (sc.size());
        r.go (L, R, &sc);
        const double before = db (rms (L, 20000, 29000)), after = db (rms (L, 31000, 32500));
        check (before > -9.4 && after - before < -12, "DUCK from the sidechain: untouched before the kick, ducked after it", before, after);
    }
    // ---- FILTER: low at 200 Hz takes a 5 kHz tone away
    {
        Rig r; r.only (0, ag::Filter); r.curve (0, ag::Filter, ag::flat (0)); r.set ("levelGuard", 0);
        auto L = sine (5000, beat, 0.5f), R = L; r.go (L, R);
        check (db (rms (L, 4000, 20000)) < -50, "FILTER at its low end: a 5 kHz tone 50 dB down", db (rms (L, 4000, 20000)));
        Rig o; o.only (0, ag::Filter); o.curve (0, ag::Filter, ag::flat (1)); o.set ("levelGuard", 0);
        auto L2 = sine (1000, beat, 0.5f), R2 = L2; o.go (L2, R2);
        check (std::abs (db (rms (L2, 4000, 20000)) - db (0.5 / std::sqrt (2))) < 0.5, "FILTER at its top: a 1 kHz tone untouched", db (rms (L2, 4000, 20000)));
    }
    // ---- TIME: a 1/64 repeat loops a 375-sample slice; 0 stops the sound
    {
        Rig r; r.only (0, ag::Time); r.curve (0, ag::Time, ag::flat (1)); r.set ("levelGuard", 0);
        auto L = noise (beat, 0.3f, 7), R = L; r.go (L, R);
        double diff = 0; for (int i = 2000; i < 12000; ++i) diff = std::max (diff, (double) std::abs (L[(size_t) i] - L[(size_t) i + 1500]));
        check (diff < 1e-6, "TIME high: a 1/64-note repeat (the output repeats every 1500 samples)", diff);
        Rig s; s.only (0, ag::Time); s.curve (0, ag::Time, ag::flat (0.5f)); s.set ("levelGuard", 0);
        auto L2 = noise (beat, 0.3f, 8), R2 = L2; const auto L20 = L2; s.go (L2, R2);
        check (L2 == L20, "TIME in the middle: the sound plays on untouched");
        Rig z; z.only (0, ag::Time); z.curve (0, ag::Time, ag::flat (0)); z.set ("levelGuard", 0);
        auto L3 = noise (beat, 0.3f, 9), R3 = L3; z.go (L3, R3);
        double moving = 0; for (int i = 20000; i < 23000; ++i) moving = std::max (moving, (double) std::abs (L3[(size_t) i] - L3[(size_t) i - 1]));
        check (moving < 1e-4, "TIME at 0: the tape has stopped", moving);
    }
    // ---- WIDTH: at 0 the sound is mono; in the middle untouched
    {
        Rig r; r.only (0, ag::Width); r.curve (0, ag::Width, ag::flat (0)); r.set ("widthAmt", 100); r.set ("lowsMono", 0); r.set ("levelGuard", 0);
        auto L = noise (beat, 0.3f, 10), R = noise (beat, 0.3f, 11); r.go (L, R);
        double side = 0; for (int i = 4000; i < 20000; ++i) side = std::max (side, (double) std::abs (L[(size_t) i] - R[(size_t) i]));
        check (side < 1e-6, "WIDTH at 0: left and right the same (mono)", side);
    }
    // ---- CRUSH: 4 bits
    {
        Rig r; r.only (0, ag::Crush); r.curve (0, ag::Crush, ag::flat (1)); r.set ("crushBits", 4); r.set ("crushDrive", 0); r.set ("crushRate", 48000); r.set ("levelGuard", 0);
        auto L = sine (300, beat, 0.9f), R = L; r.go (L, R);
        std::set<float> lv (L.begin() + 4000, L.begin() + 20000);
        check (lv.size() <= 17, "CRUSH 4 bits: at most 16 levels", (double) lv.size());
    }
    // ---- BANDS: all three band gates open: the split sums flat
    {
        for (double f : { 80.0, 1000.0, 9000.0 })
        {
            Rig r; r.only (-1, -1); r.set ("levelGuard", 0);
            for (int b = 1; b < 4; ++b) { r.set (AlligaterProcessor::onId (b, ag::Gate).toRawUTF8(), 1); r.curve (b, ag::Gate, ag::flat (1)); }
            auto L = sine (f, beat, 0.5f), R = L; r.go (L, R);
            const double g = db (rms (L, 8000, 24000)) - db (0.5 / std::sqrt (2));
            check (std::abs (g) < 0.2, "BANDS: three open bands sum flat (dB at 80 Hz / 1 kHz / 9 kHz)", f, g);
        }
        Rig r; r.only (-1, -1); r.set ("levelGuard", 0);
        r.set (AlligaterProcessor::onId (ag::High, ag::Gate).toRawUTF8(), 1); r.curve (ag::High, ag::Gate, ag::flat (0));
        auto L = sine (80, beat, 0.5f), R = L; auto H = sine (9000, beat, 0.5f), H2 = H; r.go (L, R);
        Rig r2; r2.only (-1, -1); r2.set ("levelGuard", 0); r2.set (AlligaterProcessor::onId (ag::High, ag::Gate).toRawUTF8(), 1); r2.curve (ag::High, ag::Gate, ag::flat (0)); r2.go (H, H2);
        check (db (rms (L, 8000, 24000)) > -9.4 && db (rms (H, 8000, 24000)) < -40, "BANDS: closing the high band keeps the lows, takes the highs", db (rms (L, 8000, 24000)), db (rms (H, 8000, 24000)));
    }
    // ---- MIDI: a note restarts the lanes; C1-D#1 pick patterns
    {
        Rig r; r.set ("trigger", 1); r.set ("levelGuard", 0); r.h.ppq = 3.6;
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 300);
        auto L = sine (1000, 12000, 0.5f), R = L; r.go (L, R, nullptr, &m);
        check (db (rms (L, 400, 4400)) > -9.4 && db (rms (L, 4700, 6200)) < -60, "MIDI: the note at sample 300 starts the 1/16 gate there", db (rms (L, 400, 4400)), db (rms (L, 4700, 6200)));
        juce::MidiBuffer m2; m2.addEvent (juce::MidiMessage::noteOn (1, 37, 1.0f), 0);
        auto L2 = sine (1000, 2048, 0.5f), R2 = L2; r.go (L2, R2, nullptr, &m2);
        check (r.p.engine.playingPattern.load() == 1, "MIDI: C#1 picks pattern B", r.p.engine.playingPattern.load());
    }
    // ---- NOTES: the sound's own note starts restart the lanes
    {
        Rig r; r.set ("trigger", 2); r.set ("levelGuard", 0); r.curve (0, ag::Gate, ag::gates ({ 1 }, 1, 0.1, 0, 8));
        std::vector<float> L ((size_t) beat * 2, 0.0f); for (int i = 10000; i < 40000; ++i) L[(size_t) i] = 0.4f * (float) std::sin (i * 0.05);
        auto R = L; r.go (L, R);
        check (db (rms (L, 10200, 11800)) > -14 && db (rms (L, 14000, 30000)) < -60, "NOTES: the gate starts with the note at 10000", db (rms (L, 10200, 11800)), db (rms (L, 14000, 30000)));
    }
    // ---- SWING: the second 16th starts later
    {
        auto start2 = [&] (float swing)
        {
            Rig r; r.set ("swing", swing); r.set ("levelGuard", 0); r.set ("clickMs", 0);
            std::vector<float> L ((size_t) beat, 0.5f), R = L; r.go (L, R);
            for (size_t i = 5001; i < L.size(); ++i) if (L[i] > 0.25f && L[i - 1] <= 0.25f) return (int) i;
            return -1;
        };
        check (std::abs (start2 (0) - 6000) <= 30 && std::abs (start2 (100) - 9000) <= 30, "SWING 100 %: the second 16th moves from 6000 to 9000 samples", start2 (0), start2 (100));
    }
    // ---- FOLLOW THE NOTES: notes 15 ms before each step get through
    {
        auto early = [&] (bool follow)
        {
            Rig r; r.set ("follow", follow ? 1.0f : 0.0f); r.set ("levelGuard", 0); r.set ("clickMs", 0);
            r.curve (0, ag::Gate, ag::gates ({ 1 }, 1, 0.5, 0, 8));
            std::vector<float> L ((size_t) beat * 4, 0.0f);
            for (int b = 1; b < 4; ++b) for (int i = 0; i < 6000; ++i) L[(size_t) (b * beat - 720 + i)] = 0.5f * (float) std::sin (i * 0.06) * (float) std::exp (-i / 3000.0);
            auto R = L; r.go (L, R);
            return db (rms (L, (size_t) (3 * beat - 700), (size_t) (3 * beat - 20)));
        };
        const double off = early (false), on = early (true);
        check (off < -60 && on > -15, "FOLLOW THE NOTES: a note 15 ms early is cut off without it, heard with it (dB in the 15 ms)", off, on);
    }
    // ---- GHOST: the gaps get a soft echo
    {
        Rig r; r.set ("ghost", 1); r.set ("ghostLevel", -12); r.set ("levelGuard", 0);
        auto L = sine (1000, beat * 2, 0.5f), R = L; r.go (L, R);
        const double gap = db (rms (L, (size_t) beat + 4600, (size_t) beat + 5700));
        check (gap > -40 && gap < -6, "GHOST: the gaps hold a quiet echo", gap);
    }
    // ---- LEVEL GUARD: never louder than the input's peaks
    {
        Rig r; auto L = sine (1000, beat * 4, 0.5f), R = L; r.go (L, R);
        float pk = 0; for (auto x : L) pk = std::max (pk, std::abs (x));
        check (pk < 0.5f * 1.012f, "LEVEL GUARD: no peaks above the input", pk);
        Rig q; q.set ("gateDepth", 60); auto L2 = sine (1000, beat * 8, 0.5f), R2 = L2; q.go (L2, R2);
        float pk2 = 0; for (size_t i = (size_t) beat * 4; i < L2.size(); ++i) pk2 = std::max (pk2, std::abs (L2[i]));
        check (pk2 < 0.5f * 1.012f, "LEVEL GUARD with a shallow gate: still no peaks above the input", pk2);
    }
    // ---- VARIATION: a fill in the last beat of every second bar
    {
        auto openings = [&] (int every)
        {
            Rig r; r.set ("varEvery", (float) every); r.set ("levelGuard", 0); r.set ("clickMs", 0);
            r.curve (0, ag::Gate, ag::gates ({ 1 }, 1, 0.5, 0, 8));
            std::vector<float> L ((size_t) beat * 8, 0.5f), R = L; r.go (L, R);
            int k = 0; for (size_t i = (size_t) beat * 7; i < (size_t) beat * 8; ++i) if (L[i] > 0.25f && L[i - 1] <= 0.25f) ++k;
            return k;
        };
        check (openings (0) == 1 && openings (1) == 2, "VARIATION fill: the last beat of bar 2 opens twice", openings (0), openings (1));
    }
    // ---- PATTERNS and CHAIN
    {
        Rig r; r.set ("levelGuard", 0); r.curve (0, ag::Gate, ag::flat (1), 1); r.set ("chainOn", 1); r.set ("chainBars", 0);
        r.set ("chain1", 0); r.set ("chain2", 1);
        auto L = sine (1000, beat * 8, 0.5f), R = L; r.go (L, R);
        check (db (rms (L, (size_t) beat * 4 + 4600, (size_t) beat * 4 + 5700)) > -9.4 && db (rms (L, 4600, 5700)) < -60, "CHAIN A B: bar 2 plays pattern B (open), bar 1 pattern A (gated)");
    }
    // ---- stopped: the lanes keep running at the song's tempo
    {
        Rig r; r.h.playing = false; r.set ("levelGuard", 0);
        auto L = sine (1000, beat, 0.5f), R = L; r.go (L, R);
        check (db (rms (L, 4600, 5700)) < -60 && db (rms (L, 7500, 9500)) > -9.4, "stopped: the gate still runs", db (rms (L, 4600, 5700)), db (rms (L, 7500, 9500)));
    }
    // ---- MIDI OUT
    {
        Rig r; r.set ("midiLane", 1); r.set ("midiCC", 74);
        juce::AudioBuffer<float> b (4, 512); b.clear(); juce::MidiBuffer m; int ccs = 0;
        for (int k = 0; k < 40; ++k) { m.clear(); r.p.processBlock (b, m); for (const auto e : m) if (e.getMessage().isControllerOfType (74)) ++ccs; r.h.ppq += 512 / 24000.0; }
        check (ccs > 4, "MIDI OUT: the gate lane as CC 74", ccs);
    }
    // ---- curves: text, state, undo
    {
        ag::Shape s = ag::gates ({ 2, 0, 1, 1 }, 0.25, 0.8, 0.5f, 8); s.pts[3].s = ag::Sine; s.pts[3].c = 0.3f; ag::tidy (s);
        ag::Shape t; const bool ok = ag::fromText (ag::toText (s), t);
        bool same = ok && t.pts.size() == s.pts.size() && t.len == s.len;
        for (size_t i = 0; same && i < s.pts.size(); ++i) same = std::abs (t.pts[i].t - s.pts[i].t) < 1e-9 && std::abs (t.pts[i].v - s.pts[i].v) < 1e-4 && std::abs (t.pts[i].c - s.pts[i].c) < 1e-3 && t.pts[i].s == s.pts[i].s;
        check (same, "a curve written as text and read back: the same points");
        Rig r; r.curve (ag::Mid, ag::Filter, s, 2);
        juce::MemoryBlock mb; r.p.getStateInformation (mb);
        Rig q (5); q.p.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.p.curve (ag::slotOf (2, ag::Mid, ag::Filter)).pts.size() == s.pts.size() && q.p.presetIndex() == 0, "the project saved and loaded: the curves come back");
        Rig u; const auto before = u.p.curve (ag::slotOf (0, 0, ag::Gate)).pts.size();
        u.p.undo.beginNewTransaction(); u.curve (0, ag::Gate, ag::flat (0.3f)); u.p.undo.undo();
        check (u.p.curve (ag::slotOf (0, 0, ag::Gate)).pts.size() == before, "UNDO brings the curve back", (double) before);
    }
    // ---- 4096 points, any length, every segment type: finite and in range
    {
        ag::Shape s; s.len = 256; s.pts.clear(); juce::Random rnd (3);
        for (int i = 0; i < 5000; ++i) s.pts.push_back ({ rnd.nextDouble() * 256, rnd.nextFloat(), rnd.nextFloat() * 2 - 1, rnd.nextInt (ag::kSegs) });
        ag::tidy (s); bool fine = (int) s.pts.size() <= ag::kMaxPoints; int h = -1;
        for (double t = 0; t < 256; t += 0.0137) { const float v = ag::valueAt (s, t, h); fine = fine && std::isfinite (v) && v >= -1e-6f && v <= 1 + 1e-6f; }
        check (fine, "4096 points over 64 bars, all segment types: values finite and 0..1", (double) s.pts.size());
    }
    // ---- every preset plays
    {
        bool fine = true;
        for (int i = 0; i < (int) ag::presets().size(); ++i)
        {
            Rig r (i); auto L = saws (48000, i), R = L; std::vector<float> sc ((size_t) 48000, 0.0f); for (int k = 0; k < 48000; k += 24000) sc[(size_t) k] = 0.9f;
            r.go (L, R, &sc); for (auto x : L) fine = fine && std::isfinite (x) && std::abs (x) < 4;
        }
        check (fine, "every factory preset plays (finite output)", (double) ag::presets().size());
        // each one does something: the output differs from the input over four bars
        int idle = 0; juce::String which;
        for (int i = 0; i < (int) ag::presets().size(); ++i)
        {
            Rig r (i); r.set ("mix", 100); auto L = saws (48000 * 8, 3), R = L; const auto L0 = L;
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0);
            std::vector<float> sc ((size_t) L.size(), 0.0f); for (size_t k = 0; k < sc.size(); k += 24000) for (int j = 0; j < 400; ++j) sc[k + (size_t) j] = 0.9f * (float) std::sin (j * 0.02);
            r.go (L, R, &sc, &m); double diff = 0; for (size_t k = 0; k < L.size(); ++k) diff = std::max (diff, (double) std::abs (L[k] - L0[k]));
            if (diff < 0.01) { ++idle; which << ag::presets()[(size_t) i].name << " "; }
        }
        if (idle) std::printf ("   (no change: %s)\n", which.toRawUTF8());
        check (idle == 0, "every factory preset changes the sound", (double) idle);
    }
    // ---- second batch: the jobs they are for
    {   // KICK CLEARS THE LOWS: a 60 Hz bass ducks on each kick, a 5 kHz tone in the same sound does not
        Rig r (presetNamed ("KICK CLEARS THE LOWS")); r.set ("levelGuard", 0);
        auto L = sine (60, beat * 4, 0.3f), hi = sine (5000, beat * 4, 0.3f); for (size_t k = 0; k < L.size(); ++k) L[k] += hi[k]; auto R = L;
        std::vector<float> sc ((size_t) L.size(), 0.0f); for (size_t k = 0; k < sc.size(); k += (size_t) beat) for (int j = 0; j < 2000; ++j) sc[k + (size_t) j] = 0.9f * (float) std::sin (j * 0.015);
        r.go (L, R, &sc);
        // split the result: the lows by a slow average, the highs as the rest
        std::vector<float> lo (L.size()), hp (L.size()); double z = 0; for (size_t k = 0; k < L.size(); ++k) { z += 0.01 * (L[k] - z); lo[k] = (float) z; hp[k] = L[k] - (float) z; }
        const size_t b2 = (size_t) beat * 2;
        const double loDip = db (rms (lo, b2 + 200, b2 + 1200)) - db (rms (lo, b2 + 16000, b2 + 22000)), hiDip = db (rms (hp, b2 + 200, b2 + 1200)) - db (rms (hp, b2 + 16000, b2 + 22000));
        check (loDip < -8 && std::abs (hiDip) < 1.5, "KICK CLEARS THE LOWS: on the kick the lows dip, the highs stay (dB)", loDip, hiDip);
    }
    {   // HALF-SPEED BAR: in bar 4 a 1 kHz tone comes out an octave down
        Rig r (presetNamed ("HALF-SPEED BAR")); r.set ("levelGuard", 0);
        auto L = sine (1000, beat * 16, 0.4f), R = L; r.go (L, R);
        auto zc = [&] (size_t a, size_t b) { int n = 0; for (size_t k = a + 1; k < b; ++k) if ((L[k - 1] < 0) != (L[k] < 0)) ++n; return n / 2.0 / ((b - a) / 48000.0); };
        const double f3 = zc ((size_t) beat * 9, (size_t) beat * 11), f4 = zc ((size_t) beat * 13, (size_t) beat * 15);
        check (std::abs (f3 - 1000) < 20 && std::abs (f4 - 500) < 20, "HALF-SPEED BAR: bars 1-3 at speed, bar 4 half speed (Hz)", f3, f4);
    }
    {   // MIDI SCENES: D1 (38) picks pattern C
        Rig r (presetNamed ("MIDI SCENES")); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);
        auto L = noise (4800, 0.2f, 5), R = L; r.go (L, R, nullptr, &m);
        check (r.p.engine.playingPattern.load() == 2, "MIDI SCENES: D1 switches to pattern C", r.p.engine.playingPattern.load());
    }
    {   // THREE OVER FOUR: the gate repeats every 3 beats, not every 4
        Rig r (presetNamed ("THREE OVER FOUR")); r.only (0, ag::Gate); r.set ("levelGuard", 0);
        std::vector<float> L ((size_t) beat * 8, 0.5f), R = L; r.go (L, R);
        double d3 = 0, d4 = 0; for (size_t k = 0; k < (size_t) beat * 4; ++k) { d3 += std::abs (L[k] - L[k + (size_t) beat * 3]); d4 += std::abs (L[k] - L[k + (size_t) beat * 4]); }
        check (d3 < d4 * 0.1, "THREE OVER FOUR: the gate repeats after 3 beats (it does not after 4)", d3, d4);
    }


    // ---- the window: clicks, drags, keys, typing
    {
        AlligaterProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1200, 780); pump (30);
        auto* ui = dynamic_cast<agui::AlligaterUI*> (ed->getChildComponent (0));
        auto ev = [&] (juce::Point<float> at, juce::ModifierKeys mods = {}, int clicks = 1)
        { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 1.0f, 0, 0, 0, 0, ui, ui, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), clicks, false); };
        auto click = [&] (juce::Point<float> at, juce::ModifierKeys mods = {}) { ui->mouseDown (ev (at, mods)); ui->mouseUp (ev (at, mods)); };
        auto dragFromTo = [&] (juce::Point<float> a, juce::Point<float> b, juce::ModifierKeys mods = {})
        { ui->mouseDown (ev (a, mods)); for (int k = 1; k <= 8; ++k) ui->mouseDrag (ev (a + (b - a) * (k / 8.0f), mods)); ui->mouseUp (ev (b, mods)); };
        auto at = [&] (double t, float v) { return juce::Point<float> (ui->xOf (t), ui->yOf (v)); };
        ui->selectLane (ag::Width); const int slot = ui->slot();
        p.setCurve (slot, ag::flat (0.5f)); pump (10);
        // add a point with a click: on the grid
        click (at (2.03, 0.8f));
        const auto& c1 = p.curve (slot);
        check (c1.pts.size() == 2 && std::abs (c1.pts[1].t - 2.0) < 1e-9 && std::abs (c1.pts[1].v - 0.8f) < 0.01f && ui->selection().size() == 1, "click on the curve: a new point, on the 1/16 grid, selected", c1.pts.size() > 1 ? c1.pts[1].t : -1, c1.pts.size() > 1 ? c1.pts[1].v : -1);
        // drag it one beat later and lower
        dragFromTo (at (2.0, 0.8f), at (3.0, 0.3f));
        check (std::abs (p.curve (slot).pts[1].t - 3.0) < 1e-9 && std::abs (p.curve (slot).pts[1].v - 0.3f) < 0.01f, "drag a point: it moves (on the grid)", p.curve (slot).pts[1].t, p.curve (slot).pts[1].v);
        // Alt: fine
        dragFromTo (at (3.0, 0.3f), at (4.0, 0.3f), juce::ModifierKeys::altModifier);
        check (std::abs (p.curve (slot).pts[1].t - 3.0) < 0.15 && p.curve (slot).pts[1].t > 3.0, "Alt-drag: a tenth of the move", p.curve (slot).pts[1].t);
        // undo
        p.undo.undo(); pump (5);
        check (std::abs (p.curve (slot).pts[1].t - 3.0) < 1e-9, "UNDO after a drag: back where it was", p.curve (slot).pts[1].t);
        // the arrow keys move by a tick, Shift by a grid step
        ui->selectPoints ({ 1 }); ui->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        check (std::abs (p.curve (slot).pts[1].t - (3.0 + 1 / ag::kTicks)) < 1e-9, "right arrow: one tick later", p.curve (slot).pts[1].t * ag::kTicks);
        ui->keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
        check (std::abs (p.curve (slot).pts[1].t - (3.25 + 1 / ag::kTicks)) < 1e-9, "Shift + right arrow: one grid step later", p.curve (slot).pts[1].t);
        // type a point's value (the point menu's "Type its value...")
        ui->typePointValue (1); pump (20);
        juce::TextEditor* te = nullptr; for (auto* ch : ui->getChildren()) if (auto* x = dynamic_cast<juce::TextEditor*> (ch)) te = x;
        if (te != nullptr) { te->setText ("75"); te->onReturnKey(); }
        pump (30);
        check (te != nullptr && std::abs (p.curve (slot).pts[1].v - 0.75f) < 1e-4, "the point menu's TYPE ITS VALUE, 75: its value is 75 %", p.curve (slot).pts[1].v);
        // double-click a point: it goes; the first point stays; undo brings it back
        {   const size_t n0 = p.curve (slot).pts.size();
            ui->mouseDoubleClick (ev (at (p.curve (slot).pts[1].t, p.curve (slot).pts[1].v), {}, 2)); pump (10);
            const size_t n1 = p.curve (slot).pts.size();
            ui->mouseDoubleClick (ev (at (p.curve (slot).pts[0].t, p.curve (slot).pts[0].v), {}, 2)); pump (10);
            const size_t n2 = p.curve (slot).pts.size();
            check (n1 == n0 - 1 && n2 == n1, "double-click deletes a point; the first point stays", (double) n0, (double) n1);
            p.undo.undo(); pump (5);
            check (p.curve (slot).pts.size() == n0 && std::abs (p.curve (slot).pts[1].v - 0.75f) < 1e-4, "undo brings the double-clicked point back", (double) p.curve (slot).pts.size()); }
        // bend a segment with its diamond
        const float c0 = p.curve (slot).pts[0].c;
        { const auto& s = p.curve (slot); const float hx = (ui->xOf (0) + ui->xOf (s.pts[1].t)) / 2, hy = ui->yOf (ag::segment (s.pts[0], s.pts[1].v, 0.5, 0)); dragFromTo ({ hx, hy }, { hx, hy - 40 }); }
        check (std::abs (p.curve (slot).pts[0].c - c0) > 0.2f, "drag a diamond: the segment bends", c0, p.curve (slot).pts[0].c);
        // box select, then Delete
        p.setCurve (slot, ag::gates ({ 2 }, 0.5, 0.5, 0, 8)); pump (5); ui->selectPoints ({});
        dragFromTo ({ ui->xOf (0.9), ui->editorArea().getY() + 20 }, { ui->xOf (2.1), ui->editorArea().getBottom() - 5 });
        const size_t picked = ui->selection().size(), before = p.curve (slot).pts.size();
        ui->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        check (picked == 10 && p.curve (slot).pts.size() == before - 10, "drag a box over 2.5 steps: their 10 points selected; Delete removes them", (double) picked, (double) (before - p.curve (slot).pts.size()));
        // DRAW and STEP: one point per grid step
        p.setCurve (slot, ag::flat (0.5f)); ui->setTool (1); pump (5);
        dragFromTo (at (4.01, 0.2f), at (4.99, 0.9f));
        check (p.curve (slot).pts.size() >= 4 && p.curve (slot).pts.size() <= 6, "DRAW across a beat: one point per 1/16", (double) p.curve (slot).pts.size());
        ui->setTool (5); dragFromTo (at (3.9, 0.5f), at (5.1, 0.5f));
        check (p.curve (slot).pts.size() == 1, "ERASE across it: the points are gone", (double) p.curve (slot).pts.size());
        ui->setTool (3); dragFromTo (at (1.0, 0.0f), at (3.0, 1.0f));
        check (p.curve (slot).pts.size() == 3 && std::abs (ag::valueAt (p.curve (slot), 2.0) - 0.5f) < 0.01f, "LINE from beat 1 to 3: a straight ramp", ag::valueAt (p.curve (slot), 2.0));
        ui->setTool (0);
        // the lane's on / off square, BANDS, the drawer, the theme, and every plain button
        ui->selectLane (ag::Filter); ui->repaint(); pump (40); 
        click ({ ui->tileOf (ag::Filter).getX() + 14, ui->tileOf (ag::Filter).getY() + 14 });
        check (p.param (AlligaterProcessor::onId (0, ag::Filter)) > 0.5f, "the FILTER square turns the lane on");
        ui->setOverview (true); click (ui->ovRow (3).getCentre());
        check ((int) p.pref ("band", 0) == 3 && ! (bool) p.pref ("overview", false), "BANDS: clicking the HIGH row edits the high band");
        {   // the quick shapes under the editor: a click puts that shape in the lane, as one undo step
            ui->selectBand (0); ui->selectLane (ag::Gate); pump (20); const auto before = p.curve (ui->slot()).pts.size();
            click (ui->palOf (7).getCentre());                                              // "Sine 1 bar"
            const auto& c = p.curve (ui->slot()); const float mid = ag::valueAt (c, 2.0), low = ag::valueAt (c, 4.0);
            check (c.pts.size() != before && mid > 0.9f && low < 0.1f, "quick shapes: clicking SINE 1 BAR puts it in the lane (its top, its bottom)", mid, low);
            p.undo.undo(); check (p.curve (ui->slot()).pts.size() == before, "quick shapes: one undo takes it back");
        }
        {   // the sound behind the curve: after a few seconds of sound, every slice of the shown lane holds what went in and came out
            AlligaterProcessor q; FakeHead hq; q.setPlayHead (&hq); q.prepareToPlay (48000, 512); q.engine.scopeBand.store (0); q.engine.scopeLane.store (ag::Gate);
            q.setParam (AlligaterProcessor::onId (0, ag::Gate), 1); auto L = noise (48000 * 6, 0.5f, 11), R = L; run (q, hq, L, R);
            int filled = 0, quieter = 0; constexpr int K = ag::Engine::kScopeBins;
            for (int k = 0; k < K; ++k) { const float in = q.engine.scopeInHi[k].load() - q.engine.scopeInLo[k].load(), out = q.engine.scopeOutHi[k].load() - q.engine.scopeOutLo[k].load();
                if (in > 0.5f) ++filled; if (out < 0.5f * in) ++quieter; }
            check (filled == K && quieter >= K / 8, "the sound behind the curve: every slice filled after 6 s; the gate's closed parts show quieter out than in", filled, quieter);
            // the same with FOLLOW THE NOTES on (the gate's time leans to the notes; the slices must still all fill)
            AlligaterProcessor f; FakeHead hf; f.setPlayHead (&hf); f.prepareToPlay (48000, 512);
            { const auto& pl = ag::presets(); for (size_t i = 0; i < pl.size(); ++i) if (juce::String (pl[i].name) == "FOLLOWED CHOPS") f.applyPreset ((int) i); }
            auto L2 = saws (48000 * 6, 4), R2 = L2; run (f, hf, L2, R2);
            int filled2 = 0; for (int k = 0; k < K; ++k) if (f.engine.scopeInHi[k].load() - f.engine.scopeInLo[k].load() > 0.05f) ++filled2;
            check (filled2 > K * 9 / 10, "the sound behind the curve with FOLLOW THE NOTES: the slices fill too", filled2);
        }
        ui->setDrawer (true); pump (10);
        check (ui->getHeight() == 940, "MORE opens the drawer", ui->getHeight());
        int clicked = 0;
        for (auto& it : std::vector<agui::AlligaterUI::Item> (ui->items()))
            if (it.click && it.label != "PRESET" && it.label != "SHAPES" && it.label != "GRID" && it.label != "LENGTH" && it.label != "UNDO") { click (it.r.getCentre()); pump (2); ++clicked; }
        auto L = saws (48000, 1), R = L; run (p, h, L, R); bool fine = true; for (auto x : L) fine = fine && std::isfinite (x);
        check (clicked > 40 && fine, "every button clicked once, sound still fine", clicked);
        ed.reset(); pump (20);
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
