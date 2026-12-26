// MASTERFUSE engine tests (KnobDSP.h alone, no JUCE). Prints each check and ALL OK at the end, or exits 1.
//   CLEAN at unity passes the sound unchanged (only delayed); MODERN WIDE is the original path
//   the phase cost of each split (the same measurement as tools/stress phase)
//   the limiter holds true peaks under the ceiling with TRUE PEAK on, and only the samples with it off
//   TREE leaves a mono sound alone and narrows the side by band
//   switching the split, the tree and true peak mid-stream stays finite and click-free
#include "KnobDSP.h"
#include <complex>
#include <cstdio>
#include <functional>
#include <random>

using cd = std::complex<double>;
static int failures = 0;
static void check (bool ok, const char* what, double v)
{
    std::printf ("%s %-62s %.3f\n", ok ? "ok  " : "FAIL", what, v);
    if (! ok) ++failures;
}

static void fft (std::vector<cd>& a, bool inv)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2 * 3.14159265358979323846 / (double) len * (inv ? 1 : -1); const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { cd w (1); for (size_t j = 0; j < len / 2; ++j) { cd u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
    if (inv) for (auto& x : a) x /= (double) n;
}

static constexpr double sr = 48000.0;

struct Setup { bool clean = false, tree = false, tp = true, limiter = true, air = true; float amount = 100.0f, pushDb = 5.0f; bool flat = false; };

static knobdsp::Params paramsFor (const Setup& s)
{
    auto p = knobdsp::measuredParams();
    if (s.flat) { for (auto& b : p.band) for (int i = 0; i < 5; ++i) { b.makeupDb[i] = 0; b.slope[i] = 0; b.widthDb[i] = 0; } for (auto& m : p.satMix) m = 0; }
    return p;
}

static void runStereo (const Setup& s, std::vector<float>& l, std::vector<float>& r, int& latency, std::function<void (knobdsp::Processor&, size_t)> each = {})
{
    knobdsp::Processor d;
    d.setParams (paramsFor (s));
    d.cleanSplit = s.clean; d.treeOn = s.tree; d.truePeak = s.tp; d.limiterEnabled = s.limiter; d.airEnabled = s.air;
    d.outputGainDb = s.pushDb + d.ceilingDb;
    d.prepare (sr); d.setAmount (s.amount); d.reset();
    latency = d.getLatency();
    for (size_t at = 0; at < l.size(); at += 512)
    {
        if (each) each (d, at);
        const int n = (int) std::min<size_t> (512, l.size() - at);
        d.process (l.data() + at, r.data() + at, n);
    }
}

// true peak, 8x through a long windowed sinc (stricter than the limiter's own 4x reading)
static double truePeakDb (const std::vector<float>& x, size_t from)
{
    const int up = 8, half = 32; double pk = 0;
    std::vector<double> h ((size_t) (2 * half * up + 1));
    for (int i = -half * up; i <= half * up; ++i)
    {
        const double t = (double) i / up, xx = 3.14159265358979323846 * t, r = (double) i / (half * up + 1);
        h[(size_t) (i + half * up)] = (std::abs (t) < 1e-12 ? 1.0 : std::sin (xx) / xx) * (0.42 + 0.5 * std::cos (3.14159265358979323846 * r) + 0.08 * std::cos (2 * 3.14159265358979323846 * r));
    }
    for (size_t n = from + half; n + half < x.size(); ++n)
        for (int f = 0; f < up; ++f)
        {
            double a = 0;
            for (int k = -half + 1; k <= half; ++k) a += x[n + (size_t) k] * h[(size_t) ((-k) * up + f + half * up)];
            pk = std::max (pk, std::abs (a));
        }
    return 20 * std::log10 (std::max (pk, 1e-12));
}

static double phaseCost (const Setup& s, int which)
{   // tools/stress phase: H from quiet noise, test signal through H and through |H|
    const int N = 32768, half = N / 2, total = (int) (sr * 12), lead = (int) sr;
    std::vector<float> x ((size_t) total), l, r; std::mt19937 rng (77); std::uniform_real_distribution<float> u (-1, 1);
    for (auto& v : x) v = u (rng) * 0.087f;
    l = x; r = x; int lat = 0; runStereo (s, l, r, lat);
    std::vector<cd> sxy ((size_t) half + 1), sxx ((size_t) half + 1);
    for (int s0 = lead; s0 + N + lat <= total; s0 += N / 2)
    {
        std::vector<cd> fx ((size_t) N), fy ((size_t) N);
        for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979323846 * i / N); fx[(size_t) i] = x[(size_t) (s0 + i)] * w; fy[(size_t) i] = l[(size_t) (s0 + i + lat)] * w; }
        fft (fx, false); fft (fy, false);
        for (int k = 0; k <= half; ++k) { sxy[(size_t) k] += fy[(size_t) k] * std::conj (fx[(size_t) k]); sxx[(size_t) k] += std::norm (fx[(size_t) k]); }
    }
    std::vector<double> sig ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        double v = 0;
        if (which == 0) { const double f0 = 38 * sr / N; for (int h = 1; f0 * h < 12000; ++h) v += 0.3 * std::sin (2 * 3.14159265358979323846 * f0 * h * i / sr) / h; }
        else { const double f0 = 100 * sr / N; for (int h = 1; f0 * h < 10000; ++h) v += 0.25 * std::sin (2 * 3.14159265358979323846 * f0 * h * i / sr) / std::pow (h, 1.2); }
        sig[(size_t) i] = v;
    }
    std::vector<cd> a ((size_t) N); for (int i = 0; i < N; ++i) a[(size_t) i] = sig[(size_t) i];
    fft (a, false);
    std::vector<cd> p ((size_t) N), z ((size_t) N);
    for (int k = 0; k <= half; ++k)
    {
        const cd H = sxx[(size_t) k].real() > 1e-30 ? sxy[(size_t) k] / sxx[(size_t) k].real() : 0.0;
        p[(size_t) k] = a[(size_t) k] * H; z[(size_t) k] = a[(size_t) k] * std::abs (H);
        if (k > 0 && k < half) { p[(size_t) (N - k)] = std::conj (p[(size_t) k]); z[(size_t) (N - k)] = std::conj (z[(size_t) k]); }
    }
    fft (p, true); fft (z, true);
    double pp = 0, pz = 0; for (int i = 0; i < N; ++i) { pp = std::max (pp, std::abs (p[(size_t) i].real())); pz = std::max (pz, std::abs (z[(size_t) i].real())); }
    return 20 * std::log10 (pp / pz);
}

// a loud, bright stereo mix stand-in: kick, saw bass, chords, hats, noise; plenty of peaks between the samples
static void music (std::vector<float>& l, std::vector<float>& r, size_t n)
{
    l.assign (n, 0.0f); r.assign (n, 0.0f); std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1, 1);
    const double pi = 3.14159265358979323846;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr, beat = std::fmod (t, 0.5);
        double kick = 0.9 * std::exp (-beat * 12) * std::sin (2 * pi * (45 * beat + 3 * (1 - std::exp (-30 * beat))));
        double bass = 0; for (int h = 1; h < 30; ++h) bass += 0.22 * std::sin (2 * pi * 55 * h * t) / h;
        double ch = 0; for (double f : { 220.0, 277.2, 329.6, 440.0 }) for (int h = 1; h < 12; ++h) ch += 0.05 * std::sin (2 * pi * f * h * t + h) / h;
        const double hat = 0.25 * std::exp (-std::fmod (t, 0.125) * 60) * u (rng);
        l[i] = (float) (kick + bass + ch + hat + 0.02 * u (rng));
        r[i] = (float) (kick + bass + 0.8 * ch + 0.7 * hat + 0.02 * u (rng));
    }
    // band-limited to 20 kHz, as real program is (white noise up to 24 kHz would put peaks between the samples that no
    // meter reads alike)
    const int taps = 63, c = taps / 2; std::vector<double> h ((size_t) taps); double sum = 0;
    for (int k = 0; k < taps; ++k) { const double t = k - c, fc = 20000.0 / sr, x = 2 * pi * fc * t; h[(size_t) k] = (t == 0 ? 2 * fc : std::sin (x) / (pi * t)) * (0.42 - 0.5 * std::cos (2 * pi * k / (taps - 1)) + 0.08 * std::cos (4 * pi * k / (taps - 1))); sum += h[(size_t) k]; }
    for (auto* ch : { &l, &r })
    {
        const auto x = *ch;
        for (size_t i = 0; i < n; ++i) { double a = 0; for (int k = 0; k < taps; ++k) { const long j = (long) i + c - k; if (j >= 0 && j < (long) n) a += h[(size_t) k] * x[(size_t) j]; } (*ch)[i] = (float) (a / sum); }
    }
}

int main()
{
    // ---- CLEAN at unity: the gentle bands add back to the input exactly
    {
        Setup s; s.clean = true; s.flat = true; s.limiter = false; s.air = false; s.pushDb = 0.1f;     // (0 dB into the limiter stage)
        // (tones up to 16 kHz: the high band's oversampler filters above 20 kHz, in both splits)
        std::vector<float> l ((size_t) sr), r;
        for (size_t i = 0; i < l.size(); ++i) { double v = 0; for (double f : { 41.0, 163.0, 700.0, 2511.0, 6000.0, 15800.0 }) v += 0.08 * std::sin (2 * 3.14159265358979323846 * f * (double) i / sr + f); l[i] = (float) v; }
        r = l; const auto x = l; int lat = 0; runStereo (s, l, r, lat);
        double err = 0; for (size_t i = (size_t) lat + 4800; i < l.size(); ++i) err = std::max (err, (double) std::abs (l[i] - x[i - (size_t) lat]));
        check (err < 1.0e-5, "CLEAN at unity: the input, delayed (largest difference)", err);
    }
    // ---- phase cost per split
    {
        Setup mw, cl; cl.clean = true;
        const double mws = phaseCost (mw, 0), mwv = phaseCost (mw, 1), cls = phaseCost (cl, 0), clv = phaseCost (cl, 1);
        check (mws > 1.5, "MODERN WIDE phase cost, saw bass 56 Hz (dB; the original, about 2.2)", mws);
        check (mwv > 1.5, "MODERN WIDE phase cost, voice 147 Hz (dB; about 2.2)", mwv);
        check (cls < 0.6, "CLEAN phase cost, saw bass 56 Hz (dB)", cls);
        check (clv < 0.7, "CLEAN phase cost, voice 147 Hz (dB)", clv);
    }
    // ---- true peak
    {
        for (int mode = 0; mode < 3; ++mode)
        {
            Setup s; s.clean = mode > 0; s.tree = mode == 2; s.pushDb = 9.0f;
            for (bool tp : { true, false })
            {
                s.tp = tp; std::vector<float> l, r; music (l, r, (size_t) (sr * 6)); int lat = 0; runStereo (s, l, r, lat);
                const double tl = std::max (truePeakDb (l, (size_t) sr), truePeakDb (r, (size_t) sr));
                float sp = 0; for (size_t i = (size_t) sr; i < l.size(); ++i) sp = std::max (sp, std::max (std::abs (l[i]), std::abs (r[i])));
                const char* name[] = { "MODERN WIDE", "CLEAN", "TREE" };
                char what[96];
                std::snprintf (what, sizeof what, "%s, push 9 dB, TRUE PEAK %s: true peak (dBTP)", name[mode], tp ? "on " : "off");
                if (tp) check (tl <= -0.05, what, tl);
                else    check (tl > -0.1, what, tl);                     // off: overs between the samples, as before
                std::snprintf (what, sizeof what, "%s, TRUE PEAK %s: sample peak (dBFS)", name[mode], tp ? "on " : "off");
                check (20 * std::log10 (sp) <= -0.099, what, 20 * std::log10 (sp));
            }
        }
    }
    // ---- TREE: mono untouched by it, side narrowed in the lows and the top
    {
        Setup a; a.clean = true; a.limiter = false; Setup b = a; b.tree = true;
        std::vector<float> l1 ((size_t) (sr * 2)), r1; std::mt19937 rng (9); std::uniform_real_distribution<float> u (-0.05f, 0.05f);
        for (auto& v : l1) v = u (rng); r1 = l1; auto l2 = l1, r2 = r1; int lat = 0;
        runStereo (a, l1, r1, lat); runStereo (b, l2, r2, lat);
        double d = 0; for (size_t i = 0; i < l1.size(); ++i) d = std::max (d, (double) std::abs (l1[i] - l2[i]));
        check (d < 1.0e-6, "TREE on a mono sound: no change (largest difference)", d);
        // side only: sine bursts in the side, side level with TREE against without
        for (double f : { 50.0, 1000.0, 14000.0 })
        {
            // a tone in the middle with a third of it in the side (in phase with it, so the floor has nothing to hold)
            std::vector<float> L1 ((size_t) (sr * 2)), R1 ((size_t) (sr * 2));
            for (size_t i = 0; i < L1.size(); ++i) { const double v = 0.05 * std::sin (2 * 3.14159265358979323846 * f * (double) i / sr); L1[i] = (float) (v * 1.33); R1[i] = (float) (v * 0.67); }
            auto L2 = L1, R2 = R1; runStereo (a, L1, R1, lat); runStereo (b, L2, R2, lat);
            double e1 = 0, e2 = 0; for (size_t i = (size_t) sr; i < L1.size(); ++i) { const double s1 = L1[i] - R1[i], s2 = L2[i] - R2[i]; e1 += s1 * s1; e2 += s2 * s2; }
            const double db = 10 * std::log10 (e2 / e1);
            char what[80]; std::snprintf (what, sizeof what, "TREE side level at %g Hz (dB against CLEAN)", f);
            if (f < 100) check (db < -4.0 && db > -8.0, what, db);
            else if (f < 5000) check (std::abs (db) < 1.5, what, db);
            else check (db < -6.0, what, db);
        }
    }
    // ---- switching while playing
    {
        Setup s; std::vector<float> l, r; music (l, r, (size_t) (sr * 8)); int lat = 0;
        auto l0 = l, r0 = r; runStereo (s, l0, r0, lat);
        double base = 0; for (size_t i = 1; i < l0.size(); ++i) base = std::max (base, (double) std::abs (l0[i] - l0[i - 1]));
        runStereo (s, l, r, lat, [] (knobdsp::Processor& d, size_t at)
        {
            const size_t step = (size_t) sr / 2, k = at / step;
            d.cleanSplit = (k % 2) == 1; d.treeOn = (k % 4) >= 2; d.truePeak = (k % 3) != 0;
        });
        bool finite = true; double jump = 0;
        for (size_t i = 1; i < l.size(); ++i) { finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]); jump = std::max (jump, (double) std::abs (l[i] - l[i - 1])); }
        check (finite, "switching the split, the tree and true peak: finite", finite ? 1 : 0);
        check (jump < base * 1.15, "switching: largest step between samples, against not switching", jump / base);
    }
    std::printf (failures == 0 ? "ALL OK\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
