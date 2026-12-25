// TARE's engine, checked with a plain compiler:   g++ -O2 -std=c++17 tests/EngineTest.cpp -o EngineTest && ./EngineTest
#include "../Source/TareDSP.h"
#include <cstdio>
#include <random>
#include <string>
using namespace tare;
static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (! ok) ++fails; }
static std::string f (double v, int d = 2) { char b[64]; std::snprintf (b, sizeof b, "%.*f", d, v); return b; }
struct Buf { std::vector<float> L, R; Buf (int n = 0) : L ((size_t) n, 0.0f), R ((size_t) n, 0.0f) {} int n() const { return (int) L.size(); } };
static Buf noise (int n, unsigned seed, double amp = 0.25) { Buf b (n); std::mt19937 g (seed); std::uniform_real_distribution<float> d (-1.0f, 1.0f); for (int i = 0; i < n; ++i) { b.L[(size_t) i] = (float) amp * d (g); b.R[(size_t) i] = (float) amp * d (g); } return b; }
static Buf sine (int n, double sr, double hz, double ampL, double ampR, double phaseR = 0) { Buf b (n); for (int i = 0; i < n; ++i) { b.L[(size_t) i] = (float) (ampL * std::sin (2 * kPi * hz * i / sr)); b.R[(size_t) i] = (float) (ampR * std::sin (2 * kPi * hz * i / sr + phaseR)); } return b; }
static Buf run (Engine& e, Buf b, int block = 512) { for (int s = 0; s < b.n(); s += block) e.process (b.L.data() + s, b.R.data() + s, std::min (block, b.n() - s)); return b; }
static Buf through (const Params& p, const Buf& in, double sr = 48000, int block = 512) { Engine e; e.prepare (sr, 4096); e.p = p; return run (e, in, block); }
static double rms (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }
static double rmsDb (const std::vector<float>& v, int a, int b) { return lin2db (rms (v, a, b)); }
// the level of one frequency in a signal (dB re amplitude 1)
static double tone (const std::vector<float>& v, int a, int b, double sr, double hz) { double c = 0, s = 0; for (int i = a; i < b; ++i) { c += v[(size_t) i] * std::cos (2 * kPi * hz * i / sr); s += v[(size_t) i] * std::sin (2 * kPi * hz * i / sr); } return lin2db (2.0 * std::sqrt (c * c + s * s) / (b - a)); }
static double maxDiff (const Buf& a, const Buf& b, int from = 0) { double d = 0; for (int i = from; i < a.n(); ++i) { d = std::max (d, (double) std::abs (a.L[(size_t) i] - b.L[(size_t) i])); d = std::max (d, (double) std::abs (a.R[(size_t) i] - b.R[(size_t) i])); } return d; }

int main()
{
    const double sr = 48000; const int N = (int) (2 * sr), T = (int) (0.5 * sr);     // T: after every glide has settled

    {   // nothing switched on: the output is the input, bit for bit, at any block size and sample rate
        bool same = true; for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 }) for (int block : { 1, 7, 64, 512, 4096 })
        { const Buf in = noise (20000, 3, 0.9); const Buf out = through (Params(), in, rate, block); same = same && std::memcmp (in.L.data(), out.L.data(), in.L.size() * 4) == 0 && std::memcmp (in.R.data(), out.R.data(), in.R.size() * 4) == 0; }
        check (same, "default settings: bit-identical to the input (5 sample rates, blocks of 1 to 4096)");
    }
    {   // TRIM and GAIN
        const Buf in = sine (N, sr, 1000, 0.25, 0.25); Params p; p.trimDb = -6.5; p.gainDb = 9.25; const Buf out = through (p, in);
        const double d = rmsDb (out.L, T, N) - rmsDb (in.L, T, N);
        Params q; q.trimDb = 12; q.gainDb = -12; const Buf o2 = through (q, in);
        check (std::abs (d - 2.75) < 0.001 && maxDiff (o2, in, T) < 1.0e-6, "TRIM -6.5 dB and GAIN +9.25 dB give " + f (d, 3) + " dB; +12 and -12 cancel");
    }
    {   // polarity, swap
        const Buf in = noise (N, 5); Params p; p.polL = true; Buf o = through (p, in); bool a = true; for (int i = T; i < N; ++i) a = a && o.L[(size_t) i] == -in.L[(size_t) i] && o.R[(size_t) i] == in.R[(size_t) i];
        Params q; q.polR = true; q.swap = true; o = through (q, in); bool b = true; for (int i = T; i < N; ++i) b = b && o.L[(size_t) i] == -in.R[(size_t) i] && o.R[(size_t) i] == in.L[(size_t) i];
        check (a && b, "polarity flips one side exactly; SWAP exchanges the sides (the flip stays with its own side's sound)");
    }
    {   // width and mono
        const Buf in = noise (N, 6); Params p; p.width = 0; Buf o = through (p, in); double e = 0; for (int i = T; i < N; ++i) { const float m = 0.5f * (in.L[(size_t) i] + in.R[(size_t) i]); e = std::max (e, (double) std::abs (o.L[(size_t) i] - m)); e = std::max (e, (double) std::abs (o.R[(size_t) i] - m)); }
        Params q; q.width = 2; Buf o2 = through (q, in); double e2 = 0; for (int i = T; i < N; ++i) { const double m = 0.5 * (in.L[(size_t) i] + in.R[(size_t) i]), sd = 0.5 * (in.L[(size_t) i] - in.R[(size_t) i]); e2 = std::max (e2, std::abs (o2.L[(size_t) i] - (m + 2 * sd))); e2 = std::max (e2, std::abs (o2.R[(size_t) i] - (m - 2 * sd))); }
        Params r; r.mono = true; Buf o3 = through (r, in); double e3 = 0; for (int i = T; i < N; ++i) e3 = std::max (e3, (double) std::abs (o3.L[(size_t) i] - o3.R[(size_t) i]));
        check (e < 1e-6 && e2 < 1e-6 && e3 == 0, "WIDTH 0 % is the mid on both sides, 200 % doubles the side, MONO makes the sides equal");
    }
    {   // pan
        const Buf in = sine (N, sr, 500, 0.3, 0.3); Params p; p.pan = 0.5; Buf o = through (p, in);
        const double dl = rmsDb (o.L, T, N) - rmsDb (in.L, T, N), dr = rmsDb (o.R, T, N) - rmsDb (in.R, T, N);
        Params q; q.pan = 1; Buf o2 = through (q, in); Params r; r.pan = -1; r.panMode = 1; const Buf diff = [&] { Buf b (N); for (int i = 0; i < N; ++i) { b.L[(size_t) i] = (float) (0.3 * std::sin (2 * kPi * 300 * i / sr)); b.R[(size_t) i] = (float) (0.2 * std::sin (2 * kPi * 900 * i / sr)); } return b; }();
        Buf o3 = through (r, diff); const double keptR = tone (o3.L, T, N, sr, 900) - lin2db (0.2), keptL = tone (o3.L, T, N, sr, 300) - lin2db (0.3);
        check (std::abs (dl + 3.01) < 0.01 && std::abs (dr) < 1e-6 && rmsDb (o2.L, T, N) < -200 && rmsDb (o3.R, T, N) < -200 && std::abs (keptR) < 0.01 && std::abs (keptL) < 0.01,
               "BALANCE half right: left " + f (dl) + " dB, right untouched; full right: left silent. STEREO PAN full left: the right side's sound arrives on the left (" + f (keptR) + " dB), nothing is lost");
    }
    {   // delay
        Buf in (N); in.L[1000] = 1.0f; in.R[1000] = -0.5f; Params p; p.delaySamples = 137; Buf o = through (p, in); int at = -1; for (int i = 0; i < N; ++i) if (std::abs (o.L[(size_t) i]) > 0.5f) { at = i; break; }
        Engine e; e.prepare (sr, 4096); const Buf nz = noise (N, 9); Buf x = nz; double worst = 0;      // the time changed while it plays: no jump bigger than the signal's own
        for (int s = 0; s < N; s += 256) { e.p.delaySamples = (s / 9600) % 2 ? 480 : 96; e.process (x.L.data() + s, x.R.data() + s, 256); }
        for (int i = 1; i < N; ++i) worst = std::max (worst, (double) std::abs (x.L[(size_t) i]));
        check (at == 1137 && o.L[1137] == 1.0f && o.R[1137] == -0.5f && worst <= 0.2501, "DELAY 137 samples: the click arrives exactly 137 later; changing the time mid-play stays inside the signal's range");
    }
    {   // low cut and high cut
        auto at = [&] (double cutLow, double cutHigh, double hz) { Params p; p.lowCutHz = cutLow; p.highCutHz = cutHigh; const Buf in = sine (N, sr, hz, 0.25, 0.25); const Buf o = through (p, in); return rmsDb (o.L, T, N) - rmsDb (in.L, T, N); };
        const double a = at (100, 0, 100), b = at (100, 0, 50), c = at (100, 0, 1000), d = at (0, 8000, 8000), e = at (0, 8000, 16000), g = at (0, 8000, 500);
        check (std::abs (a + 3.01) < 0.1 && b < -11.5 && b > -13.0 && std::abs (c) < 0.01 && std::abs (d + 3.01) < 0.1 && e < -11.5 && std::abs (g) < 0.01,
               "LOW CUT 100 Hz: " + f (a) + " dB at 100, " + f (b) + " at 50, " + f (c) + " at 1 k. HIGH CUT 8 k: " + f (d) + " at 8 k, " + f (e) + " at 16 k");
    }
    {   // bass mono
        auto side = [&] (int mode, double hz) { Params p; p.bassOn = true; p.bassHz = 120; p.bassMode = mode; const Buf in = sine (N, sr, hz, 0.25, -0.25); const Buf o = through (p, in); std::vector<float> s ((size_t) N); for (int i = 0; i < N; ++i) s[(size_t) i] = 0.5f * (o.L[(size_t) i] - o.R[(size_t) i]); return rmsDb (s, T, N) - rmsDb (in.L, T, N); };
        auto same = [&] (double hz) { Params p; p.bassOn = true; p.bassHz = 120; const Buf in = sine (N, sr, hz, 0.25, 0.25); const Buf o = through (p, in); return rmsDb (o.L, T, N) - rmsDb (in.L, T, N); };
        const double s30 = side (0, 30), s480 = side (0, 480), s2k = side (0, 2000); double flat = 0; for (double hz : { 30.0, 60.0, 120.0, 240.0, 1000.0, 8000.0 }) flat = std::max (flat, std::abs (same (hz)));
        check (s30 < -40 && s480 > -0.3 && std::abs (s2k) < 0.01 && flat < 0.01, "BASS MONO 120 Hz, SUM: side " + f (s30, 1) + " dB at 30 Hz, " + f (s480) + " at 480 Hz, " + f (s2k) + " at 2 k; a mono sound keeps its level at every frequency (worst " + f (flat, 3) + " dB)");
        {   // SUM and SHELF only touch the side: a mono sound (a buzz full of harmonics) comes out identical to the bit
            Buf in (N); for (int i = 0; i < N; ++i) { double v = 0; for (int h = 1; h < 40; ++h) v += std::sin (2 * kPi * 110 * h * i / sr) / h; in.L[(size_t) i] = in.R[(size_t) i] = (float) (0.2 * v); }
            size_t diff = 0; for (int mode : { 0, 4 }) { Params q; q.bassOn = true; q.bassHz = 120; q.bassMode = mode; const Buf o = through (q, in); for (int i = 0; i < N; ++i) diff += (o.L[(size_t) i] != in.L[(size_t) i]) + (o.R[(size_t) i] != in.R[(size_t) i]); }
            check (diff == 0, "BASS MONO SUM and SHELF: a mono sound passes identical to the bit (no phase turned, no peak raised): " + f ((double) diff, 0) + " samples differ");
            auto sh = [&] (double depth, double hz) { Params q; q.bassOn = true; q.bassHz = 120; q.bassMode = 4; q.bassDepthDb = depth; const Buf x = sine (N, sr, hz, 0.25, -0.25); const Buf o = through (q, x); std::vector<float> s ((size_t) N); for (int i = 0; i < N; ++i) s[(size_t) i] = 0.5f * (o.L[(size_t) i] - o.R[(size_t) i]); return rmsDb (s, T, N) - rmsDb (x.L, T, N); };
            const double a30 = sh (-12, 30), a2k = sh (-12, 2000), b30 = sh (-24, 30), z30 = sh (0, 30);
            check (std::abs (a30 + 12) < 0.6 && std::abs (a2k) < 0.1 && std::abs (b30 + 24) < 1.2 && std::abs (z30) < 0.01,
                   "BASS MONO SHELF 120 Hz: side " + f (a30) + " dB at 30 Hz and " + f (a2k) + " at 2 k with DEPTH -12; " + f (b30) + " at 30 Hz with -24; " + f (z30) + " with 0");
        }
        {   // BANDS: width by band with the phase floor
            Buf mono (N); for (int i = 0; i < N; ++i) { double v = 0; for (int h = 1; h < 40; ++h) v += std::sin (2 * kPi * 110 * h * i / sr) / h; mono.L[(size_t) i] = mono.R[(size_t) i] = (float) (0.2 * v); }
            Params q; q.bands.on = true; tw::treeShape (q.bands); q.width = 1.6; const Buf o = through (q, mono); size_t diff = 0;
            for (int i = 0; i < N; ++i) diff += (o.L[(size_t) i] != mono.L[(size_t) i]) + (o.R[(size_t) i] != mono.R[(size_t) i]);
            check (diff == 0, "BANDS with TREE and WIDTH 160 %: a mono sound passes identical to the bit (" + f ((double) diff, 0) + " samples differ)");
            Params u; u.bands.on = true; u.bands.floorOn = false; const Buf st = sine (N, sr, 300, 0.25, -0.1); const Buf o2 = through (u, st); diff = 0;
            for (int i = 0; i < N; ++i) diff += (o2.L[(size_t) i] != st.L[(size_t) i]) + (o2.R[(size_t) i] != st.R[(size_t) i]);
            check (diff == 0, "BANDS on at 100 % everywhere, floor off: the sound passes identical to the bit");
            auto side = [&] (const Params& pp, double hz) { const Buf x = sine (N, sr, hz, 0.25, -0.25); const Buf y = through (pp, x); std::vector<float> s ((size_t) N), s0 ((size_t) N);
                                                            for (int i = 0; i < N; ++i) { s[(size_t) i] = 0.5f * (y.L[(size_t) i] - y.R[(size_t) i]); s0[(size_t) i] = 0.5f * (x.L[(size_t) i] - x.R[(size_t) i]); } return rmsDb (s, T, N) - rmsDb (s0, T, N); };
            Params t; t.bands.on = true; tw::treeShape (t.bands); t.bands.floorOn = false;
            const double s40 = side (t, 45), s250 = side (t, 212), s1k = side (t, 1000), s4k = side (t, 4472), s16k = side (t, 16000);
            check (std::abs (s40 - 20 * std::log10 (0.5)) < 1.0 && std::abs (s250 - 20 * std::log10 (1.2)) < 1.0 && std::abs (s1k) < 1.0 && std::abs (s4k - 20 * std::log10 (1.25)) < 1.0 && std::abs (s16k - 20 * std::log10 (0.25)) < 1.5,
                   "TREE: the side " + f (s40) + " dB at 45 Hz, " + f (s250) + " at 212 Hz, " + f (s1k) + " at 1 k, " + f (s4k) + " at 4.5 k, " + f (s16k) + " at 16 k");
            // the floor: left and right opposed at 1 kHz with some middle, widened to 200 %: agreement brought up to 0 or above
            Buf opp (N); for (int i = 0; i < N; ++i) { const double v = 0.25 * std::sin (2 * kPi * 1000 * i / sr); opp.L[(size_t) i] = (float) v; opp.R[(size_t) i] = (float) (-0.7 * v); }
            Params fl; fl.bands.on = true; for (auto& w : fl.bands.width) w = 2.0; fl.bands.floorOn = true; fl.bands.floor = 0.0; const Buf o3 = through (fl, opp);
            double lr = 0, ll = 0, rr = 0; for (int i = T; i < N; ++i) { lr += (double) o3.L[(size_t) i] * o3.R[(size_t) i]; ll += (double) o3.L[(size_t) i] * o3.L[(size_t) i]; rr += (double) o3.R[(size_t) i] * o3.R[(size_t) i]; }
            const double c = lr / std::sqrt (ll * rr);
            check (c > -0.02, "PHASE FLOOR 0: an opposed sound widened to 200 % comes out with left and right agreeing at " + f (c, 3) + " (not below 0)");
            {   // PEAK: the true-peak rise from after TRIM to before GAIN; nothing on a mono sound, the rise of the side on a wide one, never the level
                Engine e; e.prepare (sr, 4096); e.p.bands.on = true; tw::treeShape (e.p.bands); e.p.trimDb = 6; e.p.gainDb = -9; run (e, mono); const bool ok1 = e.meters.peakOk.load(); const float d1 = e.meters.peakDb.load();
                Engine w; w.prepare (sr, 4096); w.p.bands.on = true; for (auto& x : w.p.bands.width) x = 2.0; w.p.bands.floorOn = false; run (w, sine (N, sr, 1000, 0.3, 0.0)); const float d2 = w.meters.peakDb.load();
                Engine z; z.prepare (sr, 4096); run (z, noise (N, 9)); const float d3 = z.meters.peakDb.load();
                // the left-only sound at 200 %: peak +3.52 dB, loudness +3.98 dB, so the peaks stand 0.46 dB lower over it
                check (ok1 && std::abs (d1) < 0.01f && std::abs (d2 + 0.46f) < 0.1f && std::abs (d3) < 0.01f,
                       "PEAK readout: " + f (d1) + " dB on a mono sound with TREE, TRIM +6 and GAIN -9; " + f (d2) + " for a sound on the left widened to 200 % (should be -0.46); " + f (d3) + " with nothing on");
                // the meter alone: harmonics at random phases in, the same harmonics all lined up in phase coming out: the peaks rise at the same loudness
                nd::PeakChange pc; pc.prepare (sr); std::mt19937 g (5); std::uniform_real_distribution<double> ph (0, 2 * kPi); double phs[40]; for (auto& v : phs) v = ph (g);
                for (int i = 0; i < N; ++i) { double a = 0, b = 0; for (int k = 1; k < 40; ++k) { a += std::cos (2 * kPi * 110 * k * i / sr + phs[k]) / k; b += std::cos (2 * kPi * 110 * k * i / sr) / k; } pc.push (0.2 * a, 0.2 * a, 0.2 * b, 0.2 * b); }
                bool ok4 = false; const double d4 = pc.change (ok4); nd::PeakChange lv; lv.prepare (sr); for (int i = 0; i < N; ++i) { const double v = 0.3 * std::sin (2 * kPi * 440 * i / sr); lv.push (v, v, 0.5 * v, 0.5 * v); } bool ok5 = false; const double d5 = lv.change (ok5);
                nd::PeakChange dk; dk.prepare (sr); for (int i = 0; i < 4 * N; ++i) { const double v = 0.3 * std::sin (2 * kPi * 70 * i / sr), g = std::fmod (i / sr, 0.5) < 0.2 ? 0.25 : 1.0; dk.push (v, v, g * v, g * v); }
                bool ok6 = false; const double d6 = dk.change (ok6);
                check (ok6 && std::abs (d6) < 0.3, "PEAK meter: a steady tone ducked 12 dB for 0.2 s of every 0.5 s reads " + f (d6) + " dB (ducking is not added peak)");
                check (ok4 && d4 > 1.0 && ok5 && std::abs (d5) < 0.01, "PEAK meter: harmonics lined up in phase read " + f (d4) + " dB (peaks up, loudness the same); a level change reads " + f (d5));
                Engine q; q.prepare (sr, 4096); q.measureIn = q.measureOut = true; q.p.gainDb = -6; run (q, sine (N, sr, 997, 0.5, 0.5));
                check (std::abs (q.meters.tpInDb.load() - lin2db (0.5)) < 0.1 && std::abs (q.meters.tpOutDb.load() - lin2db (0.25)) < 0.1, "MATCH PAIR true peaks: in " + f (q.meters.tpInDb.load()) + " dBTP, out " + f (q.meters.tpOutDb.load()) + " with GAIN -6");
            }
        }
        // LEFT and RIGHT: the lows of that side on both
        Params p; p.bassOn = true; p.bassMode = 1; Buf in (N); for (int i = 0; i < N; ++i) { in.L[(size_t) i] = (float) (0.3 * std::sin (2 * kPi * 50 * i / sr)); in.R[(size_t) i] = (float) (0.2 * std::sin (2 * kPi * 30 * i / sr)); }
        Buf o = through (p, in); const double l50 = tone (o.R, T, N, sr, 50) - lin2db (0.3), l70 = tone (o.R, T, N, sr, 30) - lin2db (0.2);
        p.bassMode = 2; o = through (p, in); const double r70 = tone (o.L, T, N, sr, 30) - lin2db (0.2), r50 = tone (o.L, T, N, sr, 50) - lin2db (0.3);
        check (std::abs (l50) < 0.4 && l70 < -40 && std::abs (r70) < 0.4 && r50 < -25, "BASS MONO LEFT: the left side's 50 Hz is on the right too (" + f (l50) + " dB) and the right's own 30 Hz is gone (" + f (l70, 0) + " dB); RIGHT the other way round");
        // ALIGNED: the two sides' lows opposed, and a quarter turn apart
        auto level = [&] (int mode, double phase) { Params q; q.bassOn = true; q.bassHz = 120; q.bassMode = mode; const Buf x = sine (3 * N, sr, 60, 0.25, 0.25, phase); const Buf y = through (q, x); return rmsDb (y.L, 2 * N, 3 * N) - rmsDb (x.L, 2 * N, 3 * N); };
        const double sumOpp = level (0, kPi), alOpp = level (3, kPi), sumQ = level (0, kPi / 2), alQ = level (3, kPi / 2), alSame = level (3, 0);
        check (sumOpp < -20 && std::abs (alOpp) < 0.5 && sumQ < -2.5 && std::abs (alQ) < 0.5 && std::abs (alSame) < 0.05,
               "ALIGNED: bass opposed between the sides: SUM loses it (" + f (sumOpp, 0) + " dB), ALIGNED keeps it (" + f (alOpp) + " dB); a quarter turn apart: SUM " + f (sumQ) + ", ALIGNED " + f (alQ) + " dB; in step: " + f (alSame) + " dB");
        Params h; h.hearLows = true; h.bassHz = 120; const Buf hi = sine (N, sr, 2000, 0.25, 0.25), lo = sine (N, sr, 40, 0.25, 0.25);
        check (rmsDb (through (h, hi).L, T, N) - rmsDb (hi.L, T, N) < -45 && std::abs (rmsDb (through (h, lo).L, T, N) - rmsDb (lo.L, T, N)) < 0.2, "HEAR: only what is under the crossover");
    }
    {   // the scale: LUFS, VU, PEAK
        std::string bad; double worst = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            Engine e; e.prepare (rate, 4096); const int n = (int) (5 * rate); run (e, sine (n, rate, 997, db2lin (-18.0), db2lin (-18.0)));
            const double lu = e.meters.weighLufs.load(), vu = e.meters.weighVuDb.load(), pk = e.meters.weighPeakDb.load();
            worst = std::max (worst, std::max (std::abs (lu + 18.0), std::max (std::abs (vu + 18.0), std::abs (pk + 18.0))));
            if (std::abs (lu + 18.0) > 0.1 || std::abs (vu + 18.0) > 0.1 || std::abs (pk + 18.0) > 0.1) bad += f (rate, 0) + ": " + f (lu) + " / " + f (vu) + " / " + f (pk) + "  ";
            Engine m; m.prepare (rate, 4096); run (m, sine (n, rate, 997, db2lin (-18.0), 0.0));
            if (std::abs (m.meters.weighLufs.load() + 21.01) > 0.1) bad += "one side only: " + f (m.meters.weighLufs.load()) + "  ";
        }
        check (bad.empty(), "a 997 Hz tone at -18 dBFS on both sides reads -18.0 LUFS, -18.0 VU and -18.0 peak at 44.1, 48 and 96 kHz (worst error " + f (worst, 3) + " dB); on one side only -21.0 LUFS " + bad);
        Engine e; e.prepare (sr, 4096); e.p.trimDb = -4; run (e, sine (N * 2, sr, 997, db2lin (-18.0), db2lin (-18.0)));
        check (std::abs (e.meters.weighLufs.load() + 22.0) < 0.1, "the scale reads after TRIM (" + f (e.meters.weighLufs.load()) + " LUFS with TRIM -4)");
    }
    {   // TARE: weigh the loudest part
        Engine e; e.prepare (sr, 4096); e.learner.start();
        // 3 s at -30, 4 s of silence, 5 s at -14: the gates leave the silence and the quiet part out
        run (e, sine ((int) (3 * sr), sr, 997, db2lin (-30.0), db2lin (-30.0))); run (e, Buf ((int) (4 * sr))); run (e, sine ((int) (5 * sr), sr, 997, db2lin (-14.0), db2lin (-14.0)));
        const double lu = e.learner.result (kMeterLufs), vu = e.learner.result (kMeterVu), pk = e.learner.result (kMeterPeak);
        Engine q; q.prepare (sr, 4096); q.learner.start(); run (q, Buf ((int) (3 * sr)));
        check (std::abs (lu + 14.0) < 0.15 && std::abs (vu + 14.0) < 0.2 && std::abs (pk + 14.0) < 0.05 && q.learner.result (kMeterLufs) < -150 && q.learner.result (kMeterVu) < -150 && q.learner.result (kMeterPeak) < -150,
               "TARE: a quiet part, a silence and a loud part at -14: it weighs the loud part (" + f (lu) + " LUFS, " + f (vu) + " VU, " + f (pk) + " peak); silence gives no result");
    }
    {   // the spirit level
        Engine a; a.prepare (sr, 4096); run (a, sine (N, sr, 300, 0.2, 0.2)); Engine b; b.prepare (sr, 4096); run (b, sine (N, sr, 300, 0.2, -0.2)); Engine c; c.prepare (sr, 4096); run (c, noise (N * 2, 12));
        Engine d; d.prepare (sr, 4096); run (d, Buf (N));
        check (a.meters.corr.load() > 0.999f && b.meters.corr.load() < -0.999f && std::abs (c.meters.corr.load()) < 0.08f && d.meters.corr.load() == 0.0f,
               "IN PHASE: +1 for equal sides, -1 for opposed sides, " + f (c.meters.corr.load()) + " for unrelated noise, 0 for silence");
    }
    {   // FLIP CHECK
        const int n = 16384, maxLag = 240; std::mt19937 g (21); std::normal_distribution<float> d (0.0f, 0.1f); std::vector<float> src ((size_t) n + 600); float lp = 0; for (auto& v : src) { lp += 0.2f * (d (g) - lp); v = lp; }
        std::vector<float> m ((size_t) n), s ((size_t) n);
        for (int i = 0; i < n; ++i) { m[(size_t) i] = src[(size_t) i + 300]; s[(size_t) i] = -0.8f * src[(size_t) i + 300 - 37] + 0.01f * d (g); }       // the other track: flipped, 37 samples behind
        const FlipResult r = analyseFlip (m.data(), s.data(), n, maxLag);
        for (int i = 0; i < n; ++i) s[(size_t) i] = 0.7f * src[(size_t) i + 300 + 90];                                                                          // the other track: 90 samples ahead, same polarity
        const FlipResult r2 = analyseFlip (m.data(), s.data(), n, maxLag);
        const FlipResult r3 = analyseFlip (m.data(), m.data(), n, maxLag);
        std::vector<float> z ((size_t) n, 0.0f), un ((size_t) n); for (auto& v : un) v = d (g);
        const FlipResult r4 = analyseFlip (m.data(), z.data(), n, maxLag), r5 = analyseFlip (m.data(), un.data(), n, maxLag);
        const FlipResult r6 = [&] { std::vector<float> t ((size_t) n); for (int i = 0; i < n; ++i) t[(size_t) i] = -0.8f * src[(size_t) i + 300 - 37]; return analyseFlip (m.data(), t.data(), n, maxLag, 37, true); }();     // already set that way
        check (r.valid && r.flip && r.lag == 37 && r.gainDb > 3 && r2.valid && ! r2.flip && r2.lag == -90 && r3.valid && ! r3.flip && r3.lag == 0 && std::abs (r3.gainDb) < 1e-9 && ! r4.valid && r5.valid && r5.lag == 0 && ! r5.flip && r6.valid && r6.flip && r6.lag == 37 && r6.gainDb == 0,
               "FLIP CHECK: a flipped copy 37 samples behind is found (flip, +37, " + f (r.gainDb, 1) + " dB fuller); a copy 90 ahead gives -90, no flip; the same signal: nothing to do; silence: no advice; unrelated: no advice; once applied: nothing more to gain");
    }
    {   // switching things while it plays: no jump bigger than the sound itself
        const Buf in = sine (N * 2, sr, 55, 0.25, 0.25); double worst = 0; std::string which;
        auto trial = [&] (const char* name, void (*flip) (Params&, bool)) { Engine e; e.prepare (sr, 4096); Buf x = in; for (int s = 0; s < x.n(); s += 128) { flip (e.p, (s / 12000) % 2 == 1); e.process (x.L.data() + s, x.R.data() + s, 128); }
            double step = 0; for (int i = 1; i < x.n(); ++i) step = std::max (step, (double) std::abs (x.L[(size_t) i] - x.L[(size_t) i - 1])); if (step > worst) { worst = step; which = name; } };
        trial ("mute", [] (Params& p, bool on) { p.mute = on; }); trial ("bass mono", [] (Params& p, bool on) { p.bassOn = on; }); trial ("low cut", [] (Params& p, bool on) { p.lowCutHz = on ? 80 : 0; });
        trial ("high cut", [] (Params& p, bool on) { p.highCutHz = on ? 3000 : 0; }); trial ("gain", [] (Params& p, bool on) { p.gainDb = on ? -12 : 6; }); trial ("mono", [] (Params& p, bool on) { p.mono = on; });
        trial ("width", [] (Params& p, bool on) { p.width = on ? 2 : 0; }); trial ("dc", [] (Params& p, bool on) { p.dc = on; }); trial ("monitor", [] (Params& p, bool on) { p.monitor = on ? 4 : 0; }); trial ("dim", [] (Params& p, bool on) { p.dim = on; });
        trial ("polarity", [] (Params& p, bool on) { p.polL = on; }); trial ("swap", [] (Params& p, bool on) { p.swap = on; }); trial ("hear", [] (Params& p, bool on) { p.hearLows = on; });
        const double own = 0.25 * 2 * kPi * 55 / sr;      // the tone's own largest step
        check (worst < 4 * own + 0.004, "13 controls switched every quarter second on a 55 Hz tone: the largest step is " + f (worst, 4) + " (" + which + "; the tone's own is " + f (own, 4) + ")");
    }
    {   // block size makes no difference; many sample rates; everything on at once stays finite
        Params p; p.trimDb = 3; p.gainDb = -2; p.polR = true; p.width = 1.4; p.pan = -0.3; p.panMode = 1; p.bassOn = true; p.bassMode = 3; p.lowCutHz = 40; p.highCutHz = 12000; p.delaySamples = 77; p.dc = true;
        const Buf in = noise (N, 31); const Buf a = through (p, in, sr, 512), b = through (p, in, sr, 37), c = through (p, in, sr, 1);
        bool finite = true; for (double rate : { 22050.0, 44100.0, 88200.0, 192000.0 }) { const Buf o = through (p, noise (30000, 4, 1.0), rate, 333); for (int i = 0; i < o.n(); ++i) finite = finite && std::isfinite (o.L[(size_t) i]) && std::isfinite (o.R[(size_t) i]); }
        check (maxDiff (a, b) == 0 && maxDiff (a, c) == 0 && finite, "blocks of 512, 37 and 1 give the same samples; 22 to 192 kHz with everything on stays finite");
    }
    {   // DC
        Buf in (N * 2); for (int i = 0; i < in.n(); ++i) { in.L[(size_t) i] = 0.1f + (float) (0.2 * std::sin (2 * kPi * 440 * i / sr)); in.R[(size_t) i] = in.L[(size_t) i]; }
        Engine e; e.prepare (sr, 4096); e.p.dc = true; const Buf o = run (e, in); double mean = 0; for (int i = N; i < 2 * N; ++i) mean += o.L[(size_t) i]; mean /= N;
        check (std::abs (mean) < 1e-4 && std::abs (e.meters.dcOffset.load() - 0.1f) < 0.01f && std::abs (tone (o.L, N, 2 * N, sr, 440) - lin2db (0.2)) < 0.01, "DC: an offset of 0.1 is measured (" + f (e.meters.dcOffset.load(), 3) + ") and removed (" + f (mean, 6) + " left); the tone is untouched");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails);
    return fails ? 1 : 0;
}
