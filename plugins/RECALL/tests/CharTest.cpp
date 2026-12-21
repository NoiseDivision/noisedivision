// Measures the character of every style: response of one pass, distortion, hiss, speed wobble, aliasing, timing.
#include "../Source/RecallDSP.h"
#include <cstdio>
#include <vector>
#include <string>
using namespace recall;
static const double SR = 48000.0;
static double goertzel (const std::vector<double>& x, int a, int n, double f)
{ double re = 0, im = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPi * i / (n - 1)); re += x[(size_t) (a + i)] * w * std::cos (2 * kPi * f * i / SR); im -= x[(size_t) (a + i)] * w * std::sin (2 * kPi * f * i / SR); } return 2.0 * std::sqrt (re * re + im * im) / (0.5 * n); }
static double rms (const std::vector<double>& x, int a, int n) { double s = 0; for (int i = 0; i < n; ++i) s += x[(size_t) (a + i)] * x[(size_t) (a + i)]; return std::sqrt (s / n); }

struct Run
{
    Engine e; Params p;
    static bool& eco() { static bool e = false; return e; }
    Run (int style, double t = 0.3) { p.eco = eco(); p.style = style; p.timeSec = t; p.feedback = 0; p.dry = 0.0; p.wet = 1.0; e.p = p; e.prepare (SR); }
    std::vector<double> go (const std::vector<double>& in, int ch = 0, std::vector<double>* other = nullptr)
    {
        e.setParams (p); std::vector<double> out (in.size()); if (other) other->resize (in.size());
        for (size_t i = 0; i < in.size(); i += 256)
        { float L[256], R[256]; const int n = (int) std::min<size_t> (256, in.size() - i); for (int k = 0; k < n; ++k) L[k] = R[k] = (float) in[i + (size_t) k];
          e.process (L, R, n); for (int k = 0; k < n; ++k) { out[i + (size_t) k] = ch == 0 ? L[k] : R[k]; if (other) (*other)[i + (size_t) k] = ch == 0 ? R[k] : L[k]; } }
        return out;
    }
};
static std::vector<double> sine (double f, double db, double sec) { std::vector<double> x ((size_t) (sec * SR)); for (size_t i = 0; i < x.size(); ++i) x[i] = db2lin (db) * std::sin (2 * kPi * f * i / SR); return x; }

int main (int argc, char** argv)
{
    Run::eco() = argc > 1 && std::string (argv[1]) == "eco"; std::printf ("ENGINE: %s\n\n", Run::eco() ? "ECO (two passes in a loop)" : "FULL (six separate repeats)");
    const bool full = argc > 1;
    const double fr[] = { 30, 50, 70, 100, 150, 250, 500, 1000, 2000, 3000, 4000, 5000, 6000, 8000, 10000, 12000, 15000, 18000 }; const int NF = 18;
    std::printf ("ONE PASS, level against 500 Hz (dB), tone at -24 dBFS, time 300 ms\n%-9s", "Hz");
    for (double f : fr) std::printf ("%6.0f", f);
    std::printf ("   low -3dB  high -3dB\n");
    for (int s = 0; s < kStyles; ++s)
    {
        double lev[NF];
        for (int k = 0; k < NF; ++k) { Run r (s); auto y = r.go (sine (fr[k], -24, 1.6)); lev[k] = lin2db (rms (y, (int) (0.9 * SR), (int) (0.6 * SR)) * std::sqrt (2.0)); }
        std::printf ("%-9s", kStyleNames[s]); for (int k = 0; k < NF; ++k) std::printf ("%6.1f", lev[k] - lev[6]);
        double lo = 0, hi = 0; for (int k = 0; k < 6; ++k) if (lev[k] - lev[6] < -3 && lev[k + 1] - lev[6] >= -3) lo = fr[k] + (fr[k + 1] - fr[k]) * (-3 - (lev[k] - lev[6])) / ((lev[k + 1] - lev[k]));
        for (int k = 6; k < NF - 1; ++k) if (lev[k] - lev[6] >= -3 && lev[k + 1] - lev[6] < -3) { hi = fr[k] + (fr[k + 1] - fr[k]) * ((lev[k] - lev[6]) + 3) / (lev[k] - lev[k + 1]); break; }
        std::printf ("   %7.0f  %8.0f   (500 Hz at %.1f dB re input)\n", lo, hi, lev[6] + 24);
    }
    std::printf ("\nDISTORTION (220 Hz), HISS (silence), SPEED WOBBLE (1 kHz), JUNK (everything that is not the tone or its 2nd/3rd harmonic)\n");
    std::printf ("%-9s  H2@-18  H3@-18  H2@-6   H3@-6   gain@-6  hiss dBFS  wobble %%pk  junk@2.5k  junk@6k\n", "");
    for (int s = 0; s < kStyles; ++s)
    {
        double h[2][3], g6 = 0;
        for (int l = 0; l < 2; ++l) { Run r (s); auto y = r.go (sine (220, l ? -6 : -18, 1.6)); for (int k = 0; k < 3; ++k) h[l][k] = lin2db (goertzel (y, (int) (0.9 * SR), (int) (0.6 * SR), 220.0 * (k + 1))); if (l) g6 = h[1][0] + 6; }
        Run rn (s); auto yn = rn.go (std::vector<double> ((size_t) (2 * SR), 0.0)); const double hiss = lin2db (rms (yn, (int) SR, (int) (0.9 * SR)));
        // wobble: frequency of the 1 kHz tone, block by block (zero crossings over 20 ms)
        Run rw (s); auto yw = rw.go (sine (1000, -18, 6.0)); double dmax = 0;
        { std::vector<double> fq; for (int a = (int) SR; a + 960 < (int) yw.size(); a += 240) { double first = -1, last = -1; int cnt = 0; for (int i = a; i < a + 960; ++i) if (yw[(size_t) i] <= 0 && yw[(size_t) i + 1] > 0) { const double t = i + yw[(size_t) i] / (yw[(size_t) i] - yw[(size_t) i + 1]); if (first < 0) first = t; last = t; ++cnt; } if (cnt > 2) fq.push_back ((cnt - 1) * SR / (last - first)); }
          double mean = 0; for (double v : fq) mean += v; mean /= std::max<size_t> (1, fq.size()); for (double v : fq) dmax = std::max (dmax, std::abs (v - mean) / mean * 100.0); }
        double junk[2];
        for (int j = 0; j < 2; ++j) { const double f = j ? 6000.0 : 2500.0; Run r (s); auto y = r.go (sine (f, -18, 1.6)); const int a = (int) (0.9 * SR), n = (int) (0.6 * SR);
            std::vector<double> res (y.begin() + a, y.begin() + a + n); double f1 = 0;
            for (int hmn = 1; hmn <= 3; ++hmn) { double sc = 0, cc = 0; for (int i = 0; i < n; ++i) { sc += res[(size_t) i] * std::sin (2 * kPi * f * hmn * i / SR); cc += res[(size_t) i] * std::cos (2 * kPi * f * hmn * i / SR); } sc *= 2.0 / n; cc *= 2.0 / n;
                for (int i = 0; i < n; ++i) res[(size_t) i] -= sc * std::sin (2 * kPi * f * hmn * i / SR) + cc * std::cos (2 * kPi * f * hmn * i / SR); if (hmn == 1) f1 = std::sqrt ((sc * sc + cc * cc) / 2.0); }
            junk[j] = lin2db (rms (res, 0, n)) - lin2db (std::max (f1, 1.0e-9)); }
        if (kStyleDefs[s].wowPct > 0 || kStyleDefs[s].chorusPct > 0) junk[0] = junk[1] = 0.0;   // a wobbling tone cannot be measured this way
        std::printf ("%-9s  %6.1f  %6.1f  %6.1f  %6.1f  %6.1f   %7.1f    %6.3f     %6.1f    %6.1f\n", kStyleNames[s], h[0][1] - h[0][0], h[0][2] - h[0][0], h[1][1] - h[1][0], h[1][2] - h[1][0], g6, hiss, dmax, junk[0], junk[1]);
    }
    std::printf ("\nREPEATS: a 20 ms burst at 400 Hz, feedback 0.5, time 300 ms. Level of repeat 1..5 against the burst (dB)\n");
    for (int s = 0; s < kStyles; ++s)
    {
        Run r (s); r.p.feedback = 0.5; std::vector<double> in ((size_t) (2.4 * SR), 0.0); for (int i = 0; i < 960; ++i) in[(size_t) (4800 + i)] = db2lin (-12) * std::sin (2 * kPi * 400 * i / SR) * (0.5 - 0.5 * std::cos (2 * kPi * i / 959.0));
        auto y = r.go (in); const double ref = rms (in, 4800, 960); std::printf ("%-9s", kStyleNames[s]);
        for (int k = 1; k <= 5; ++k) { const int a = 4800 + (int) (k * 0.3 * SR) - 480; double best = 0; int bi = 0; for (int o = 0; o < 960; o += 8) { const double v = rms (y, a + o, 960); if (v > best) { best = v; bi = o; } } std::printf ("  %6.1f dB (%+5.1f ms)", lin2db (best / ref), (bi - 480) * 1000.0 / SR); }
        std::printf ("\n");
    }
    // ---- behaviour
    auto burst = [] (double sec, double at) { std::vector<double> in ((size_t) (sec * SR), 0.0); for (int i = 0; i < 480; ++i) in[(size_t) ((int) (at * SR) + i)] = 0.25 * std::sin (2 * kPi * 500 * i / SR) * (0.5 - 0.5 * std::cos (2 * kPi * i / 479.0)); return in; };
    auto peaks = [] (const std::vector<double>& y, double from, int count, double minGap) { std::vector<std::pair<double,double>> out; std::vector<double> e (y.size() / 48); for (size_t i = 0; i < e.size(); ++i) e[i] = rms (y, (int) i * 48, 48);
        double thr = 0; for (double v : e) thr = std::max (thr, v); thr *= 0.02; size_t i = (size_t) (from * 1000); while (i + 1 < e.size() && (int) out.size() < count) { if (e[i] > thr) { size_t j = i, best = i; while (j < e.size() && j < i + (size_t) (minGap * 1000)) { if (e[j] > e[best]) best = j; ++j; } out.push_back ({ best * 0.001, lin2db (e[best]) }); i = j; } else ++i; } return out; };
    std::printf ("\nFEEL (CLEAN, time 250 ms, feedback 0.6): when the repeats land after the burst (ms) and their level (dB)\n");
    struct Case { const char* name; double swing, feel, accent; bool pp; }; const Case cases[] = { { "straight", 0, 0, 0, false }, { "swing +0.2", 0.2, 0, 0, false }, { "feel -5 %", 0, -0.05, 0, false }, { "accent +1", 0, 0, 1, false }, { "accent -1", 0, 0, -1, false }, { "ping-pong", 0, 0, 0, true } };
    for (const auto& c : cases)
    {
        Run r (kClean, 0.25); r.p.feedback = 0.6; r.p.swing = c.swing; r.p.feel = c.feel; r.p.accent = c.accent; r.p.pingPong = c.pp; std::vector<double> right;
        auto y = r.go (burst (2.0, 0.1), 0, &right); auto pl = peaks (y, 0.12, 5, 0.1); std::printf ("  %-11s L:", c.name); for (auto& q : pl) std::printf (" %5.0f ms %5.1f |", (q.first - 0.1) * 1000 - 5, q.second);
        if (c.pp) { auto pr = peaks (right, 0.12, 3, 0.1); std::printf ("  R:"); for (auto& q : pr) std::printf (" %5.0f ms %5.1f |", (q.first - 0.1) * 1000 - 5, q.second); }
        std::printf ("\n");
    }
    std::printf ("\nSTABILITY: feedback 1.0 for 20 s after a loud burst, then the level of the loop (dBFS). FREEZE the same. Feedback 1.05: the highest sample.\n");
    for (int s = 0; s < kStyles; ++s)
    {
        double res[3];
        for (int m = 0; m < 3; ++m) { Run r (s, 0.3); r.p.feedback = m == 2 ? 1.05 : 1.0; r.p.freeze = false; std::vector<double> in ((size_t) (20 * SR), 0.0); for (int i = 0; i < 9600; ++i) in[(size_t) (480 + i)] = 0.7 * std::sin (2 * kPi * 300 * i / SR);
            r.e.setParams (r.p); std::vector<double> out (in.size()); double pk = 0;
            for (size_t i = 0; i < in.size(); i += 256) { float L[256], R[256]; const int n = (int) std::min<size_t> (256, in.size() - i); for (int k = 0; k < n; ++k) L[k] = R[k] = (float) in[i + (size_t) k]; if (m == 1 && i > 24000) { r.p.freeze = true; r.e.setParams (r.p); } r.e.process (L, R, n); for (int k = 0; k < n; ++k) { out[i + (size_t) k] = L[k]; pk = std::max (pk, (double) std::abs (L[k])); } }
            res[m] = m == 2 ? lin2db (pk) : lin2db (rms (out, (int) (18.5 * SR), (int) (1.2 * SR))); }
        std::printf ("  %-9s feedback 1.0: %7.1f   freeze: %7.1f   feedback 1.05 peak: %6.1f dBFS\n", kStyleNames[s], res[0], res[1], res[2]);
    }
    std::printf ("\nTIME CHANGE while a 440 Hz tone repeats (300 -> 200 ms): the pitch heard in the next 100 ms\n");
    for (int s = 0; s < kStyles; ++s)
    {
        Run r (s, 0.3); r.e.setParams (r.p); auto in = sine (440, -18, 2.0); std::vector<double> out (in.size());
        for (size_t i = 0; i < in.size(); i += 64) { float L[64], R[64]; const int n = (int) std::min<size_t> (64, in.size() - i); for (int k = 0; k < n; ++k) L[k] = R[k] = (float) in[i + (size_t) k]; if (i == 48000) { r.p.timeSec = 0.2; r.e.setParams (r.p); } r.e.process (L, R, n); for (int k = 0; k < n; ++k) out[i + (size_t) k] = L[k]; }
        double fmax = 0; for (int a = 48000 + 240; a < 48000 + 4800; a += 240) { double first = -1, last = -1; int cnt = 0; for (int i = a; i < a + 480; ++i) if (out[(size_t) i] <= 0 && out[(size_t) i + 1] > 0) { const double tt = i + out[(size_t) i] / (out[(size_t) i] - out[(size_t) i + 1]); if (first < 0) first = tt; last = tt; ++cnt; } if (cnt > 2) fmax = std::max (fmax, (cnt - 1) * SR / (last - first)); }
        std::printf ("  %-9s highest %.0f Hz (%s)\n", kStyleNames[s], fmax, fmax > 470 ? "slides up, like the machine" : "no slide");
    }
    std::printf ("\nTHROW auto (CLEAN, 400 ms): three 'words' of 150 ms with 60 ms gaps, then silence. What comes out wet, by time\n");
    {
        Run r (kClean, 0.4); r.p.throwMode = 1; r.p.feedback = 0.4; std::vector<double> in ((size_t) (3.0 * SR), 0.0);
        for (int wd = 0; wd < 3; ++wd) for (int i = 0; i < 7200; ++i) in[(size_t) ((int) (0.2 * SR) + wd * 10080 + i)] = 0.25 * std::sin (2 * kPi * (300 + 100 * wd) * i / SR) * std::min (1.0, std::min (i, 7200 - i) / 240.0);
        auto y = r.go (in); std::printf ("  input words at 200-350, 410-560, 620-770 ms. Wet level per 50 ms from 200 ms: ");
        for (int a = (int) (0.2 * SR); a < (int) (2.0 * SR); a += 2400) { const double v = lin2db (rms (y, a, 2400)); if (v > -60) std::printf ("%d:%.0f ", a / 48, v); } std::printf ("\n");
    }
    std::printf ("\nCLEAR (CLEAN): echoes of a noise burst while a 1 kHz tone plays dry. Wet level by band, CLEAR 0 against CLEAR 1 (dB change)\n");
    {
        double lv[2][6]; const double bf[6] = { 150, 400, 1000, 2500, 5000, 10000 };
        for (int m = 0; m < 2; ++m)
        {
            Run r (kClean, 0.3); r.p.feedback = 0.7; r.p.clear = m; r.e.setParams (r.p); Rng g; const int N = (int) (3 * SR); std::vector<double> wet ((size_t) N);
            for (int i = 0; i < N; i += 256) { float L[256], R[256], KL[256], KR[256]; for (int k = 0; k < 256 && i + k < N; ++k) { const double nz = i + k < 4800 ? 0.2 * g.next() : 0.0; const double tone = i + k > 24000 ? 0.2 * std::sin (2 * kPi * 1000 * (i + k) / SR) : 0.0; L[k] = R[k] = (float) nz; KL[k] = KR[k] = (float) (nz + tone); }
                const int n = std::min (256, N - i); r.e.process (L, R, n, KL, KR); for (int k = 0; k < n; ++k) wet[(size_t) (i + k)] = L[k]; }
            for (int b = 0; b < 6; ++b) { Biquad bp; bp.bandpass (bf[b], 2.0, SR); double sq = 0; int c = 0; for (int i = 28800; i < N; ++i) { const double v = bp.tick (wet[(size_t) i]); if (i > 33600) { sq += v * v; ++c; } } lv[m][b] = lin2db (std::sqrt (sq / c)); }
        }
        std::printf ("  "); for (int b = 0; b < 6; ++b) std::printf ("%5.0f Hz: %+5.1f   ", bf[b], lv[1][b] - lv[0][b]); std::printf ("\n");
    }
    if (full) {}
    return 0;
}
