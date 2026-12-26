// CLEAN against MODERN WIDE (the fitted model of the reference): third-octave levels of pink noise at each AMOUNT point and
// input level (limiter off), and the harmonics of tones. Build: g++ -O2 -std=c++17 -ISource tests/CleanMatch.cpp
// Run with no arguments for the table; "low high drive" to try other CLEAN fits; OBJ=1 for one summary line.
#include "KnobDSP.h"
#include <complex>
#include <cstdio>
#include <random>
#include <string>
#include <cstdlib>

using cd = std::complex<double>;
static void fft (std::vector<cd>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * M_PI / (double) len; const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { cd w (1); for (size_t j = 0; j < len / 2; ++j) { cd u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
}
static const double sr = 48000;
static const double kCentres[] = { 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
static const int kNb = 30;

static std::vector<float> pink (size_t n, double rmsDb, unsigned seed)
{
    std::mt19937 g (seed); std::normal_distribution<double> u (0, 1);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0; std::vector<double> y (n);
    for (size_t i = 0; i < n; ++i)
    {   // Kellet's pink filter
        const double w = u (g);
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        y[i] = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362; b6 = w * 0.115926;
    }
    double e = 0; for (double v : y) e += v * v; const double k = std::pow (10, rmsDb / 20) / std::sqrt (e / n);
    std::vector<float> o (n); for (size_t i = 0; i < n; ++i) o[i] = (float) (y[i] * k); return o;
}

static void bands (const std::vector<float>& x, size_t from, double* out)
{   // averaged power per third octave
    const int N = 16384; std::vector<double> acc (N / 2 + 1, 0.0); int segs = 0;
    for (size_t s0 = from; s0 + N <= x.size(); s0 += N / 2, ++segs)
    {
        std::vector<cd> a (N); for (int i = 0; i < N; ++i) a[i] = x[s0 + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / N));
        fft (a); for (int k = 0; k <= N / 2; ++k) acc[k] += std::norm (a[k]);
    }
    for (int b = 0; b < kNb; ++b)
    {
        const double lo = kCentres[b] / std::pow (2, 1.0 / 6), hi = kCentres[b] * std::pow (2, 1.0 / 6); double e = 0;
        for (int k = (int) std::ceil (lo * N / sr); k <= (int) std::floor (hi * N / sr); ++k) e += acc[k];
        out[b] = 10 * std::log10 (e / segs + 1e-30);
    }
}

struct Out { std::vector<float> l, r; };
static float gLow = 1, gHigh = 1, gDrive = 1;
static Out run (bool clean, float amount, const std::vector<float>& inL, const std::vector<float>& inR)
{
    knobdsp::Processor d; d.setParams (knobdsp::measuredParams());
    d.cleanLowScale = gLow; d.cleanHighScale = gHigh; d.cleanDrive = gDrive;
    d.cleanSplit = clean; d.limiterEnabled = false; d.outputGainDb = 0.0f;
    d.prepare (sr); d.setAmount (amount); d.reset();
    Out o { inL, inR };
    for (size_t at = 0; at < o.l.size(); at += 512) d.process (o.l.data() + at, o.r.data() + at, (int) std::min<size_t> (512, o.l.size() - at));
    return o;
}

int main (int argc, char** argv)
{
    const bool detail = argc > 4;
    if (argc > 3) { gLow = std::atof (argv[1]); gHigh = std::atof (argv[2]); gDrive = std::atof (argv[3]); }
    const size_t n = (size_t) (sr * (std::getenv ("OBJ") ? 6 : 12));
    const bool obj = std::getenv ("OBJ") != nullptr; double se = 0, ss = 0; int ne = 0; double worstAll = 0;
    if (! obj) std::printf ("CLEAN minus MODERN WIDE, third octaves of pink noise (dB). Columns: AMOUNT (knob %%), input RMS, then the worst band and the bands.\n");
    for (double rms : { -30.0, -20.0, -14.0, -8.0 })
        for (float ref : { 0.0f, 50.0f, 100.0f, 150.0f, 200.0f })
        {
            auto l = pink (n, rms, 11), r = pink (n, rms, 12);
            for (size_t i = 0; i < n; ++i) { const float m = 0.5f * (l[i] + r[i]); l[i] = 0.7f * m + 0.3f * l[i]; r[i] = 0.7f * m + 0.3f * r[i]; }   // a mix-like correlation
            auto a = run (false, ref, l, r), b = run (true, ref, l, r);
            double ma[kNb], mb[kNb], sa[kNb], sb[kNb];
            std::vector<float> am (n), bm (n), as (n), bs (n);
            for (size_t i = 0; i < n; ++i) { am[i] = a.l[i] + a.r[i]; bm[i] = b.l[i] + b.r[i]; as[i] = a.l[i] - a.r[i]; bs[i] = b.l[i] - b.r[i]; }
            bands (am, (size_t) sr, ma); bands (bm, (size_t) sr, mb); bands (as, (size_t) sr, sa); bands (bs, (size_t) sr, sb);
            double worst = 0, worstS = 0; int wb = 0;
            for (int k = 0; k < kNb; ++k) { if (std::abs (mb[k] - ma[k]) > std::abs (worst)) { worst = mb[k] - ma[k]; wb = k; } if (std::abs (sb[k] - sa[k]) > std::abs (worstS)) worstS = sb[k] - sa[k]; }
            for (int k = 2; k < 29; ++k) { se += (mb[k] - ma[k]) * (mb[k] - ma[k]); ss += (sb[k] - sa[k]) * (sb[k] - sa[k]); ++ne; }
            worstAll = std::max (worstAll, std::abs (worst));
            if (obj) continue;
            std::printf ("AMOUNT %3.0f%%  in %+5.0f dB  mid worst %+5.2f dB at %5g Hz, side worst %+5.2f", ref / 2, rms, worst, kCentres[wb], worstS);
            if (detail) { std::printf ("  |"); for (int k = 0; k < kNb; k += 1) std::printf (" %+.1f", mb[k] - ma[k]); }
            std::printf ("\n");
        }
    // harmonics: 60 Hz and 1 kHz tones, loud, at the default and full AMOUNT
    double te = 0; int nt = 0;
    if (! obj) std::printf ("\nTHD (2nd..9th harmonics), MODERN WIDE / CLEAN:\n");
    for (double f : { 60.0, 1000.0, 5000.0 })
        for (float ref : { 100.0f, 200.0f })
            for (double lev : { -12.0, -6.0 })
            {
                std::vector<float> x (n / 2); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10, lev / 20) * std::sin (2 * M_PI * f * i / sr));
                double thd[2];
                for (int c = 0; c < 2; ++c)
                {
                    auto o = run (c == 1, ref, x, x);
                    const int N = 32768; std::vector<cd> a (N); for (int i = 0; i < N; ++i) a[i] = o.l[(size_t) sr + i] * (0.5 - 0.5 * std::cos (2 * M_PI * i / N));
                    fft (a);
                    auto at = [&] (double fr) { double e = 0; const int k0 = (int) std::round (fr * N / sr); for (int k = k0 - 3; k <= k0 + 3; ++k) if (k > 0 && k < N / 2) e += std::norm (a[k]); return e; };
                    double h = 0; for (int k = 2; k <= 9 && f * k < 22000; ++k) h += at (f * k);
                    thd[c] = 100 * std::sqrt (h / at (f));
                }
                te += std::pow (20 * std::log10 (thd[1] / thd[0]), 2); ++nt;
                if (! obj) std::printf ("  %5g Hz at %+3.0f dBFS, AMOUNT %3.0f%%: %.2f %% / %.2f %%\n", f, lev, ref / 2, thd[0], thd[1]);
            }
    std::printf ("OBJ low %.3f high %.3f drive %.3f | mid rms %.3f dB, side rms %.3f dB, worst mid %.2f dB | THD ratio rms %.2f dB\n",
                 gLow, gHigh, gDrive, std::sqrt (se / ne), std::sqrt (ss / ne), worstAll, std::sqrt (te / nt));
    return 0;
}
