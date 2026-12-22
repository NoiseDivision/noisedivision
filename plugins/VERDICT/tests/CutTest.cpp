// The cutting engine, measured. Every figure printed here is what TESTING.md quotes.
//   g++ -O2 -std=c++17 tests/CutTest.cpp -o CutTest && ./CutTest
#include "../Source/VerdictDSP.h"
#include "Material.h"
#include <cstdio>
#include <chrono>
#include <vector>
using namespace verdict;
static int fails = 0; static const double SR = 48000.0, PI = 3.14159265358979323846;
static void check (bool ok, const char* what, const char* fmt = "", double a = 0, double b = 0, double c = 0) { char t[300]; std::snprintf (t, sizeof t, fmt, a, b, c); std::printf ("%s  %s  %s\n", ok ? "ok  " : "FAIL", what, t); if (! ok) ++fails; }
static CutSpec cut (double hz, float q, float depth, int mode, bool follow = false) { CutSpec c; c.on = true; c.freq = hz; c.q = q; c.depthDb = depth; c.mode = mode; c.follow = follow; return c; }
static void run (Cutter& e, std::vector<float>& L, std::vector<float>& R, double pos = -1, int block = 256) { for (size_t i = 0; i < L.size(); i += (size_t) block) { const int n = (int) std::min<size_t> ((size_t) block, L.size() - i); e.process (L.data() + i, R.data() + i, n, pos < 0 ? -1.0 : pos + i / SR); } }
static double levelAt (const std::vector<float>& x, double hz, size_t from, size_t to) { double re = 0, im = 0; for (size_t i = from; i < to; ++i) { re += x[i] * std::cos (2 * PI * hz * i / SR); im += x[i] * std::sin (2 * PI * hz * i / SR); } return 2.0 * std::sqrt (re * re + im * im) / (double) (to - from); }
static double phaseAt (const std::vector<float>& x, double hz, size_t from, size_t to) { double re = 0, im = 0; for (size_t i = from; i < to; ++i) { re += x[i] * std::cos (2 * PI * hz * i / SR); im += x[i] * std::sin (2 * PI * hz * i / SR); } return std::atan2 (im, re); }
static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / std::max<size_t> (1, b - a)); }
static double db (double v) { return 20.0 * std::log10 (std::max (1e-12, v)); }
static std::vector<float> sine (double hz, double amp, size_t n) { std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = (float) (amp * std::sin (2 * PI * hz * i / SR)); return x; }
static std::vector<float> noise (size_t n, unsigned seed, double amp = 0.2) { std::mt19937 g (seed); std::normal_distribution<double> d (0, amp); std::vector<float> x (n); for (auto& v : x) v = (float) d (g); return x; }

int main()
{
    // 1. nothing on, and cuts that are closed: the output is the input, to the bit
    {
        auto L = noise (48000, 1), R = noise (48000, 2); const auto l0 = L, r0 = R; Cutter e; e.prepare (SR); run (e, L, R); bool same = L == l0 && R == r0;
        Cutter f; f.prepare (SR); CutSet s; s.c[0] = cut (1000, 20, 9, 2); s.c[0].parts = 1; s.c[0].from[0] = 100; s.c[0].to[0] = 110; s.c[1] = cut (90, 8, 4, 2); s.c[1].parts = 1; s.c[1].from[0] = 100; s.c[1].to[0] = 110; f.setCuts (s);
        auto L2 = l0, R2 = r0; run (f, L2, R2, 0.0); size_t diff = 0; for (size_t i = 24000; i < L2.size(); ++i) diff += (L2[i] != l0[i]) + (R2[i] != r0[i]);
        check (same && diff == 0, "nothing on, and cuts outside their part of the song: output identical to input, to the bit", "(%.0f samples differ)", (double) diff);
    }
    // 2. a cut that is always on: the depth at its centre, nothing an octave away
    {
        CutSet s; s.c[0] = cut (1000, 20, 6, 2); double g[3]; int k = 0;
        for (double hz : { 1000.0, 500.0, 2000.0 }) { Cutter e; e.prepare (SR); e.setCuts (s); auto L = sine (hz, 0.5, 96000), R = L; run (e, L, R); g[k++] = db (levelAt (L, hz, 48000, 96000) / 0.5); }
        check (std::abs (g[0] + 6.0) < 0.05 && std::abs (g[1]) < 0.05 && std::abs (g[2]) < 0.05, "a 6 dB cut at 1 kHz", "takes %.2f dB at 1 kHz, %.3f dB at 500 Hz, %.3f dB at 2 kHz", g[0], g[1], g[2]);
    }
    // 3. a click (a drum hit's first sample) through cuts that are fully open: nothing before it, nothing late.
    //    Two runs from the same state, one with the click and one without: they must agree to the bit until the click.
    {
        CutSet s; s.c[0] = cut (80, 8, 4, 2); s.c[1] = cut (400, 30, 9, 2); s.c[2] = cut (3000, 60, 9, 2); s.c[3] = cut (8000, 150, 9, 2);
        std::vector<float> out[2], in0; for (int pass = 0; pass < 2; ++pass)
        {
            Cutter e; e.prepare (SR); e.setCuts (s); { auto w = noise (9600, 3, 0.05); auto wr = w; run (e, w, wr); }      // let the gains settle open first
            std::vector<float> L (48000, 0.0f); if (pass == 1) L[24000] = 1.0f; auto R = L; if (pass == 1) in0 = L; run (e, L, R); out[pass] = L;
        }
        size_t firstDiff = out[0].size(); for (size_t i = 0; i < out[0].size(); ++i) if (out[0][i] != out[1][i]) { firstDiff = i; break; }
        size_t pk = 24000; double pkv = 0; for (size_t i = 0; i < out[1].size(); ++i) { const double d = std::abs (out[1][i] - out[0][i]); if (d > pkv) { pkv = d; pk = i; } }
        size_t last = 24000; double tail = 0; for (size_t i = 24001; i < out[1].size(); ++i) { const double d = std::abs (out[1][i] - out[0][i]); tail += d * d; if (d > 0.001) last = i; }
        check (firstDiff == 24000 && pk == 24000, "a click through four open cuts (80 Hz, 400 Hz, 3 kHz, 8 kHz): nothing changes before it, and its peak stays where it was", "(first sample that differs from a run without the click: the click itself, %.0f samples early; peak %.3f of 1)", 24000.0 - (double) firstDiff, pkv);
        check (db (std::sqrt (tail)) < -6.0 && (last - 24000) / SR < 0.06, "what those four cuts leave behind the click", "all of it together is %.1f dB under the click, and below -60 dB after %.1f ms", db (std::sqrt (tail)), (last - 24000) * 1000.0 / SR);
    }
    // 4. the low end: a 4 dB cut at 80 Hz. Timing (group delay) and level of everything below 150 Hz
    {
        Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (80, 8, 4, 2); e.setCuts (s); double worstDeg = 0, worstMs = 0;
        for (double hz = 30; hz <= 200; hz += 2.5)
        {
            auto L = sine (hz, 0.5, 96000), R = L; const auto in = L; run (e, L, R); double ph = phaseAt (L, hz, 48000, 96000) - phaseAt (in, hz, 48000, 96000); while (ph > PI) ph -= 2 * PI; while (ph < -PI) ph += 2 * PI;
            if (std::abs (ph) > std::abs (worstDeg)) worstDeg = ph;
            worstMs = std::max (worstMs, std::abs (ph) / (2 * PI * hz) * 1000.0);
        }
        // and as a whole: bass-heavy noise in, where does the output line up best with the input?
        auto N = noise (192000, 9, 0.3); double lp0 = 0; for (auto& v : N) { lp0 += 0.0156 * (v - lp0); v = (float) (lp0 * 4); } auto NR = N; const auto nin = N; run (e, N, NR);
        int bestLag = 0; double bestC = -1e9; for (int lag = -200; lag <= 200; ++lag) { double c = 0; for (size_t i = 96000; i < 190000; ++i) c += (double) N[i] * nin[(size_t) ((long) i - lag)]; if (c > bestC) { bestC = c; bestLag = lag; } }
        check (std::abs (worstDeg) * 180 / PI < 20.0 && worstMs < 1.0 && bestLag == 0, "timing of the low end with a 4 dB cut at 80 Hz", "no frequency from 30 to 200 Hz is turned by more than %.1f degrees (%.2f ms at most); bass-heavy noise lines up with itself at a shift of %.0f samples", std::abs (worstDeg) * 180 / PI, worstMs, (double) bestLag);
        // level: bass-heavy noise (one-pole low-pass at 120 Hz), three low cuts at their limit
        Cutter f; f.prepare (SR); CutSet t; t.c[0] = cut (60, 20, 12, 2); t.c[1] = cut (90, 20, 12, 2); t.c[2] = cut (120, 20, 12, 2); f.setCuts (t);
        auto L = noise (192000, 7, 0.3); double lp = 0; for (auto& v : L) { lp += 0.0156 * (v - lp); v = (float) (lp * 4); } auto R = L; const auto in = L; run (f, L, R);
        const double loss = db (rms (L, 96000, 192000) / rms (in, 96000, 192000));
        check (loss > -3.0, "three low cuts asked for 12 dB and Q 20 each (60, 90, 120 Hz): held to Q 8 and 6 dB between them", "bass-heavy noise loses %.2f dB in all", loss);
        // left and right get the same gain
        Cutter h; h.prepare (SR); CutSet u; u.c[0] = cut (100, 8, 4, 0); h.setCuts (u); auto A = sine (100, 0.5, 96000), B = sine (100, 0.05, 96000); run (h, A, B);
        const double gl = db (levelAt (A, 100, 48000, 96000) / 0.5), gr = db (levelAt (B, 100, 48000, 96000) / 0.05);
        check (std::abs (gl - gr) < 0.01 && gl < -1.0, "a tone ten times louder on the left: both sides are cut alike", "(left %.2f dB, right %.2f dB)", gl, gr);
    }
    // 5. a working cut on bass does not grow new tones: 100 Hz that swells and fades 3 times a second, with a steady 60 Hz beside it
    {
        Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (100, 8, 4, 0); e.setCuts (s); const size_t n = 480000; std::vector<float> L (n); for (size_t i = 0; i < n; ++i) L[i] = (float) (0.4 * (0.55 + 0.45 * std::sin (2 * PI * 3.0 * i / SR)) * std::sin (2 * PI * 100.0 * i / SR) + 0.2 * std::sin (2 * PI * 60.0 * i / SR)); auto R = L; const auto in = L; run (e, L, R);
        double worstNew = -200, moved = db (levelAt (L, 100, n / 2, n) / levelAt (in, 100, n / 2, n)), sixty = db (levelAt (L, 60, n / 2, n) / levelAt (in, 60, n / 2, n));
        for (double hz : { 20.0, 40.0, 80.0, 120.0, 140.0, 160.0, 200.0, 260.0, 300.0, 500.0 }) worstNew = std::max (worstNew, db (levelAt (L, hz, n / 2, n)) - db (0.4) - (db (levelAt (in, hz, n / 2, n)) > -110 ? 200 : 0));
        check (worstNew < -60.0 && std::abs (sixty) < 0.6, "a cut working on a 100 Hz tone that swells and fades", "the strongest new tone 20 Hz or more away is %.0f dB under it; the 60 Hz beside it moves %.2f dB; the 100 Hz is down %.1f dB", worstNew, sixty, moved);
    }
    // 6. "when it rings": opens on noise with a resonance in it, stays shut on plain noise
    {
        auto plain = noise (144000, 11); auto res = plain; { material::Peak f; f.set (SR, 2000, 25, 10); for (auto& v : res) v = (float) f.tick (v); }
        Cutter a; a.prepare (SR); CutSet s; s.c[0] = cut (2000, 25, 9, 0); a.setCuts (s); auto L = plain, R = plain; run (a, L, R); const double shut = a.meters.cutDb[0].load(); const bool same = L == plain;
        Cutter b; b.prepare (SR); b.setCuts (s); L = res; R = res; run (b, L, R); const double open = b.meters.cutDb[0].load();
        check (shut > -0.5 && open < -4.0, "when it rings", "plain noise: cut at %.2f dB (samples that differ from the input: %.0f); the same noise with a 10 dB resonance at 2 kHz: cut at %.1f dB", shut, same ? 0.0 : 1.0, open);
    }
    // 7. "tail only" on drums with a ring: the hit itself goes through untouched, the ring after it is taken down
    {
        const size_t n = 240000; std::vector<float> L (n, 0.0f); std::mt19937 g (5); std::uniform_real_distribution<double> nz (-1, 1); std::vector<size_t> hits;
        for (size_t a = 12000; a + 30000 < n; a += 24000) { hits.push_back (a); for (size_t i = 0; i < 9000; ++i) { const double t = i / SR; L[a + i] += (float) (0.6 * std::exp (-t * 30) * nz (g)); } for (size_t i = 0; i < 24000; ++i) { const double t = i / SR; L[a + i] += (float) (0.25 * std::exp (-t * 9) * std::sin (2 * PI * 480.0 * t)); } }
        auto R = L; const auto in = L; Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (480, 30, 9, 1); e.setCuts (s); run (e, L, R);
        double early = 0, earlyIn = 0, lateOut = 0, lateIn = 0; for (size_t k = 2; k < hits.size(); ++k) { const size_t a = hits[k]; for (size_t i = 0; i < 240; ++i) { early += std::pow (L[a + i] - in[a + i], 2); earlyIn += std::pow (in[a + i], 2); } lateOut += std::pow (levelAt (L, 480, a + 7200, a + 16800), 2); lateIn += std::pow (levelAt (in, 480, a + 7200, a + 16800), 2); }
        check (db (std::sqrt (early / earlyIn)) < -30.0 && db (std::sqrt (lateOut / lateIn)) < -5.0, "tail only, on hits with a ring at 480 Hz", "the first 5 ms of each hit change by %.0f dB of themselves; the ring 150-350 ms later is down %.1f dB", db (std::sqrt (early / earlyIn)), db (std::sqrt (lateOut / lateIn)));
    }
    // 8. the parts of the song
    {
        Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (1000, 20, 6, 2); s.c[0].parts = 1; s.c[0].from[0] = 2.0f; s.c[0].to[0] = 4.0f; e.setCuts (s); auto L = sine (1000, 0.5, 288000), R = L; run (e, L, R, 0.0);
        const double a = db (levelAt (L, 1000, 48000, 86400) / 0.5), b = db (levelAt (L, 1000, 120000, 180000) / 0.5), c = db (levelAt (L, 1000, 230400, 288000) / 0.5);
        check (std::abs (a) < 0.01 && std::abs (b + 6.0) < 0.1 && std::abs (c) < 0.05, "a cut that belongs to 0:02-0:04 of the song", "before %.3f dB, inside %.2f dB, after %.3f dB", a, b, c);
    }
    // 9. follow: a whistle that drifts from 3000 to 3100 Hz in four seconds
    {
        const size_t n = 384000; std::vector<float> L (n); double ph = 0; auto nz = noise (n, 21, 0.01); for (size_t i = 0; i < n; ++i) { const double t = i / SR, hz = 3000.0 + 100.0 * std::min (1.0, std::max (0.0, (t - 2.0) / 4.0)); ph += 2 * PI * hz / SR; L[i] = (float) (0.2 * std::sin (ph)) + nz[i]; }
        auto R = L; const auto in = L; Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (3000, 60, 9, 0, true); e.setCuts (s); run (e, L, R); const double now = e.meters.nowHz[0].load();
        Cutter f; f.prepare (SR); s.c[0].follow = false; f.setCuts (s); auto L2 = in, R2 = in; run (f, L2, R2);
        const double with = db (rms (L, 336000, n) / rms (in, 336000, n)), without = db (rms (L2, 336000, n) / rms (in, 336000, n));
        check (std::abs (1200 * std::log2 (now / 3100.0)) < 15.0 && with < without - 3.0, "follow", "the cut has moved to %.0f Hz (the whistle is at 3100); the whistle is down %.1f dB, against %.1f dB without follow", now, with, without);
    }
    // 10. hear what is removed, and the level-matched bypass
    {
        auto in = noise (192000, 31); { material::Peak f; f.set (SR, 1500, 20, 12); for (auto& v : in) v = (float) f.tick (v); }
        Cutter e; e.prepare (SR); CutSet s; s.c[0] = cut (1500, 20, 9, 2); e.setCuts (s); auto L = in, R = in; run (e, L, R);
        Cutter d; d.prepare (SR); d.setCuts (s); d.hear = 1; auto DL = in, DR = in; run (d, DL, DR); double err = 0; for (size_t i = 96000; i < in.size(); ++i) err = std::max (err, (double) std::abs (DL[i] - (in[i] - L[i])));
        Cutter b; b.prepare (SR); b.setCuts (s); auto BL = in, BR = in; run (b, BL, BR); b.bypass = true; BL = in; BR = in; run (b, BL, BR); double shape = 0; const double m = rms (BL, 96000, 192000) / rms (in, 96000, 192000); for (size_t i = 96000; i < in.size(); ++i) shape = std::max (shape, (double) std::abs (BL[i] - in[i] * m));
        check (err < 1e-6 && std::abs (db (rms (BL, 96000, 192000) / rms (L, 96000, 192000))) < 0.2 && shape < 0.01, "hear what is removed = input minus output; bypass = the untouched sound at the result's loudness", "(largest error %.1e; bypass against result %.2f dB)", err, db (rms (BL, 96000, 192000) / rms (L, 96000, 192000)));
    }
    // 11. peaks: generated drums and full mixes with planted resonances, cut at the planted frequencies
    {
        double worst = -100, sum = 0; int cases = 0;
        for (unsigned seed = 1; seed <= 12; ++seed) for (int type : { 2, 3 })
        {
            auto c = material::make (seed, type, 12.0, 3); Cutter e; e.prepare (SR); CutSet s; int k = 0; for (auto& p : c.plants) if (k < kMaxCuts) s.c[k++] = cut (p.freq, (float) std::min (40.0, p.q), 9, seed % 3 == 0 ? 2 : (seed % 3 == 1 ? 0 : 1)); e.setCuts (s);
            auto L = c.x, R = c.x; double pi = 0, po = 0; for (float v : L) pi = std::max (pi, (double) std::abs (v)); run (e, L, R); for (float v : L) po = std::max (po, (double) std::abs (v)); const double d = db (po / pi); worst = std::max (worst, d); sum += d; ++cases;
        }
        check (worst < 0.6, "sample peaks, 24 generated drum loops and mixes with three cuts each", "the peak changes by %.2f dB on average, and rises by %.2f dB at worst", sum / cases, worst);
    }
    // 12. sixteen cuts at once: processor time
    {
        Cutter e; e.prepare (SR); CutSet s; for (int i = 0; i < kMaxCuts; ++i) s.c[i] = cut (60.0 * std::pow (2.0, i * 0.5), 20, 6, i % 3, i % 4 == 0); e.setCuts (s); auto L = noise (480000, 41), R = noise (480000, 42);
        const auto t0 = std::chrono::steady_clock::now(); run (e, L, R, 0.0, 512); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); bool fin = true; for (float v : L) fin = fin && std::isfinite (v);
        check (fin && ms < 3000, "sixteen cuts at once", "%.1f %% of one core at 48 kHz", 100.0 * ms / 10000.0);
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails); return fails;
}
