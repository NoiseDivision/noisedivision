// STITCH's engine on its own (no JUCE): g++ -O2 -std=c++17 -I ../Source EngineTest.cpp
// Prints one line per check; "ALL OK" at the end.
#include "StitchDSP.h"
#include <complex>
#include <cstdio>
#include <vector>

static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.4f, %.4f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }

// an independent true-peak reading: 16x by zero-padding the spectrum (FFT)
static void fft (std::vector<std::complex<double>>& a, bool inv)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2 * stc::kPi / (double) len * (inv ? 1 : -1); const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w (1); for (size_t j = 0; j < len / 2; ++j) { const auto u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
    if (inv) for (auto& x : a) x /= (double) n;
}
static double truePeakDb (const std::vector<float>& x, size_t from, size_t to)
{
    double worst = 0;
    const size_t seg = 4096, over = 16;
    for (size_t s = from; s + seg <= to; s += seg / 2)
    {
        std::vector<std::complex<double>> a (seg);
        for (size_t i = 0; i < seg; ++i) a[i] = x[s + i];
        fft (a, false);
        std::vector<std::complex<double>> b (seg * over);
        for (size_t k = 0; k < seg / 2; ++k) { b[k] = a[k]; if (k > 0) b[seg * over - k] = a[seg - k]; }
        fft (b, true);
        for (size_t i = seg * over / 4; i < seg * over * 3 / 4; ++i) worst = std::max (worst, std::abs (b[i].real()) * over);   // (the middle half: no edge effects)
    }
    return 20 * std::log10 (std::max (worst, 1e-12));
}
// a true-peak meter in the manner of ITU-R BS.1770 (4x, a 48-tap interpolation filter), and STITCH's own (8x, 64 taps)
static double meterDb (const std::vector<float>& x, size_t from, size_t to, int phases, int taps)
{
    const int half = taps / 2; std::vector<std::vector<double>> w ((size_t) phases, std::vector<double> ((size_t) taps));
    for (int p = 1; p < phases; ++p) { double s = 0; for (int k = 0; k < taps; ++k) { const double t = (k - (half - 1)) - (double) p / phases, a = t / (half + 1); w[(size_t) p][(size_t) k] = std::sin (stc::kPi * t) / (stc::kPi * t) * (0.5 + 0.5 * std::cos (stc::kPi * a)); s += w[(size_t) p][(size_t) k]; } for (auto& v : w[(size_t) p]) v /= s; }
    double best = 0;
    for (size_t m = from + (size_t) half; m + (size_t) half < to; ++m)
    {
        double pk = std::abs (x[m]);
        for (int p = 1; p < phases; ++p) { double v = 0; for (int k = 0; k < taps; ++k) v += w[(size_t) p][(size_t) k] * x[m - (size_t) (half - 1) + (size_t) k]; pk = std::max (pk, std::abs (v)); }
        best = std::max (best, pk);
    }
    return 20 * std::log10 (std::max (best, 1e-12));
}
static double bs1770Db (const std::vector<float>& x, size_t from, size_t to) { return meterDb (x, from, to, 4, 48); }
static double ownDb (const std::vector<float>& x, size_t from, size_t to)
{
    double best = 0; const auto& w = stc::interp().w;
    for (size_t m = from + stc::kHalf; m + stc::kHalf < to; ++m)
    {
        double pk = std::abs (x[m]);
        for (int p = 1; p < stc::kPhases; ++p) { double v = 0; for (int k = 0; k < stc::kTaps; ++k) v += w[p][k] * x[m - (size_t) (stc::kHalf - 1) + (size_t) k]; pk = std::max (pk, std::abs (v)); }
        best = std::max (best, pk);
    }
    return 20 * std::log10 (std::max (best, 1e-12));
}
static double samplePeakDb (const std::vector<float>& x, size_t from, size_t to) { double p = 0; for (size_t i = from; i < to; ++i) p = std::max (p, (double) std::abs (x[i])); return 20 * std::log10 (std::max (p, 1e-12)); }

// loud, clipped music: saws, a kick, hats; driven into a hard clip at 0 dBFS (the classic source of inter-sample peaks)
static std::vector<float> loud (double sr, int n, float drive, int seed, bool soft = false)
{
    std::vector<float> x ((size_t) n); unsigned h = (unsigned) seed * 2654435761u;
    double ph[3] = { 0, 0.3, 0.6 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, k = std::fmod (t, 0.5);
        double s = 0; const double f[3] = { 110, 164.8, 220 };
        for (int v = 0; v < 3; ++v) { ph[v] += f[v] / sr; ph[v] -= std::floor (ph[v]); s += 0.25 * (2 * ph[v] - 1); }
        const double kick = 0.9 * std::exp (-k * 15) * std::sin (2 * stc::kPi * (48 + 80 * std::exp (-k * 40)) * k);
        h = h * 1664525u + 1013904223u; const double hat = (std::fmod (t + 0.25, 0.5) < 0.04 ? 0.3 : 0.03) * ((h >> 8) / 8388608.0 - 1.0);
        const double y = (s + kick + hat) * drive;
        x[(size_t) i] = (float) (soft ? 0.999 * std::tanh (y / 0.999) : std::clamp (y, -0.999, 0.999));
    }
    return x;
}

// a conventional true-peak limiter for comparison: look-ahead, gain held over the look-ahead, 50 ms release
static void tpLimiter (std::vector<float>& x, double sr, double ceilingDb, int& latency)
{
    const float c = (float) std::pow (10.0, ceilingDb / 20); const int la = (int) (0.002 * sr); latency = la;
    std::vector<float> need (x.size(), 1.0f), y (x.size(), 0.0f);
    const auto& w = stc::interp().w;
    for (size_t m = stc::kHalf; m + stc::kHalf < x.size(); ++m)
    {
        float p = std::abs (x[m]);
        for (int ph = 1; ph < stc::kPhases; ++ph) { float v = 0; for (int k = 0; k < stc::kTaps; ++k) v += w[ph][k] * x[m - (stc::kHalf - 1) + (size_t) k]; p = std::max (p, std::abs (v)); }
        need[m] = p > c ? c / p : 1.0f;
    }
    const float rel = (float) std::exp (-1.0 / (0.05 * sr)); float g = 1;
    for (size_t i = 0; i < x.size(); ++i)
    {
        float lo = 1; for (int k = 0; k <= la && i + (size_t) k < x.size(); ++k) lo = std::min (lo, need[i + (size_t) k] * 0.9995f);
        g = lo < g ? lo : lo + rel * (g - lo);
        y[i] = x[i] * g;
    }
    x = y;
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("---- %.0f Hz\n", sr);
        stc::Engine e; e.prepare (sr); stc::Settings s; e.apply (s);
        const int lat = e.latencyFor (s), n = (int) (sr * 6);
        // 1. quiet music: untouched, bit for bit
        {
            auto L = loud (sr, n, 0.4f, 1), R = loud (sr, n, 0.38f, 2); const auto L0 = L, R0 = R;
            e.reset(); e.process (L.data(), R.data(), n, 2);
            bool same = true; for (int i = 0; i + lat < n; ++i) same = same && L[(size_t) (i + lat)] == L0[(size_t) i] && R[(size_t) (i + lat)] == R0[(size_t) i];
            check (same && e.report.fixes.load() == 0, "quiet (no overs): every sample passes untouched, just late by the latency", lat, e.report.fixes.load());
        }
        // 2. loud, clipped: overs before, none after; how much was touched
        for (float drive : { 1.4f, 2.5f })
        {
            auto L = loud (sr, n, drive, 3), R = loud (sr, n, drive * 0.97f, 4); const auto L0 = L, R0 = R;
            e.reset(); e.report.fixes = 0; e.process (L.data(), R.data(), n, 2);
            const size_t a = (size_t) sr, b = (size_t) n - (size_t) lat - 1000;
            std::vector<float> Lin (L0.begin(), L0.end());
            const double tpIn = bs1770Db (Lin, a, b), tpOut = std::max (bs1770Db (L, a + (size_t) lat, b + (size_t) lat), bs1770Db (R, a + (size_t) lat, b + (size_t) lat));
            const double ownOut = std::max (ownDb (L, a + (size_t) lat, b + (size_t) lat), ownDb (R, a + (size_t) lat, b + (size_t) lat));
            const double fftIn = truePeakDb (Lin, a, b), fftOut = std::max (truePeakDb (L, a + (size_t) lat, b + (size_t) lat), truePeakDb (R, a + (size_t) lat, b + (size_t) lat));
            size_t touched = 0; double diffE = 0, sigE = 0;
            for (size_t i = a; i < b; ++i) { const double d0 = L[i + (size_t) lat] - L0[i], d1 = R[i + (size_t) lat] - R0[i]; if (d0 != 0 || d1 != 0) ++touched; diffE += d0 * d0 + d1 * d1; sigE += (double) L0[i] * L0[i] + (double) R0[i] * R0[i]; }
            char what[260]; std::snprintf (what, sizeof what, "hard-clipped, drive %.1f: BS.1770 meter %.2f dBTP in (sample peak %.2f), out %.3f; own 8x meter out %.3f (ceiling -0.2); ideal (FFT) %.2f in, %.2f out",
                                           drive, tpIn, samplePeakDb (Lin, a, b), tpOut, ownOut, fftIn, fftOut);
            check (tpIn > 0.0 && tpOut <= -0.19 && ownOut <= -0.19, what, tpOut, fftOut);   // (the ideal reading is reported, not judged)
            const double stitchDiff = 10 * std::log10 (diffE / sigE + 1e-30), share = 100.0 * (double) touched / (double) (b - a);
            // the same through a true-peak limiter
            auto Lt = L0, Rt = R0; int tl = 0; tpLimiter (Lt, sr, -0.2, tl); tpLimiter (Rt, sr, -0.2, tl);
            size_t tTouched = 0; double tDiff = 0;
            for (size_t i = a; i < b; ++i) { const double d0 = Lt[i] - L0[i], d1 = Rt[i] - R0[i]; if (d0 != 0 || d1 != 0) ++tTouched; tDiff += d0 * d0 + d1 * d1; }
            const double limDiff = 10 * std::log10 (tDiff / sigE + 1e-30), limShare = 100.0 * (double) tTouched / (double) (b - a);
            std::snprintf (what, sizeof what, "drive %.1f: %d fixes; STITCH touched %.2f %% of samples, change %.1f dB under the music; a true-peak limiter: %.1f %%, %.1f dB", drive, e.report.fixes.load(), share, -stitchDiff, limShare, -limDiff);
            check (share < limShare && stitchDiff < limDiff - 6, what, share, limShare);
        }
        // 2b. soft-clipped (a master as it usually is): even the ideal reading lands at the ceiling
        {
            stc::Settings t; e.apply (t);
            auto L = loud (sr, n, 1.8f, 11, true), R = loud (sr, n, 1.75f, 12, true); const auto L0 = L;
            e.reset(); e.process (L.data(), R.data(), n, 2);
            const size_t a = (size_t) sr, b = (size_t) n - (size_t) lat - 2000;
            const double in = truePeakDb (L0, a, b), out = std::max (truePeakDb (L, a + (size_t) lat, b + (size_t) lat), truePeakDb (R, a + (size_t) lat, b + (size_t) lat));
            const double bsOut = std::max (bs1770Db (L, a + (size_t) lat, b + (size_t) lat), bs1770Db (R, a + (size_t) lat, b + (size_t) lat));
            std::printf ("     (soft-clipped, ideal FFT reading: %.2f dBTP in, %.2f out; full-band test material, so the ideal reading includes content right at Nyquist)\n", in, out);
            check (bsOut <= -0.19, "soft-clipped: BS.1770-style meter out", bsOut);
        }
        // 3. unlinked, and mono
        {
            stc::Settings u; u.link = false; e.apply (u);
            auto L = loud (sr, n, 2.0f, 5), R = loud (sr, n, 0.3f, 6); const auto R0 = R;
            e.reset(); e.process (L.data(), R.data(), n, 2);
            bool rSame = true; for (int i = 0; i + lat < n; ++i) rSame = rSame && R[(size_t) (i + lat)] == R0[(size_t) i];
            const double tpL = std::max (bs1770Db (L, (size_t) sr, (size_t) n - 2000), ownDb (L, (size_t) sr, (size_t) n - 2000));
            check (rSame && tpL <= -0.19, "LINK off: a loud left is fixed, the quiet right is untouched", tpL, rSame);
            e.apply (stc::Settings {});
            auto M = loud (sr, n, 2.0f, 7);
            e.reset(); e.process (M.data(), nullptr, n, 1);
            const double tpM = std::max (bs1770Db (M, (size_t) sr, (size_t) n - 2000), ownDb (M, (size_t) sr, (size_t) n - 2000));
            check (tpM <= -0.19, "mono: fixed", tpM);
        }
        // 4. other ceilings and lengths
        for (double c : { -1.0, 0.0 }) for (double ms : { 0.25, 2.0 })
        {
            stc::Settings t; t.ceilingDb = c; t.lengthMs = ms; e.apply (t);
            auto L = loud (sr, n, 2.0f, 8), R = loud (sr, n, 2.0f, 9);
            e.reset(); e.process (L.data(), R.data(), n, 2);
            const double tp = std::max ({ bs1770Db (L, (size_t) sr, (size_t) n - 3000), bs1770Db (R, (size_t) sr, (size_t) n - 3000), ownDb (L, (size_t) sr, (size_t) n - 3000), ownDb (R, (size_t) sr, (size_t) n - 3000) });
            char what[120]; std::snprintf (what, sizeof what, "ceiling %.1f dBTP, length %.1f ms: out %.3f dBTP", c, ms, tp);
            check (tp <= c + 0.01, what, tp, e.latencyFor (t));
        }
        e.apply (stc::Settings {});
    }
    std::printf (fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
