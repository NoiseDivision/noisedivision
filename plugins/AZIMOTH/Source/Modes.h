// AZIMOTH prototype: the tails that aren't rooms (PLATE, SPRING) and the shaped ones (GATED, BLOOM), plus a diffuser for rough walls.
#pragma once
#include <cmath>
#include <vector>
#include <algorithm>

// (M_PI is not standard C++: MSVC does not define it)
static constexpr double kModesPi = 3.14159265358979323846;

struct Ring
{
    std::vector<float> b; int w = 0, n = 1;
    void init (int len) { n = 1; while (n < len + 8) n <<= 1; b.assign ((size_t) n, 0.0f); w = 0; }
    void push (double x) { b[(size_t) w] = (float) x; w = (w + 1) & (n - 1); }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); }
    double at (double d) const { const int i = (int) d; const double f = d - i; const double a = b[(size_t) ((w - 1 - i) & (n - 1))], c = b[(size_t) ((w - 2 - i) & (n - 1))]; return a + (c - a) * f; }
};

// Schroeder allpass with a delay line: y = -g x + d ; d' = x + g y
struct AP
{
    Ring r; double len = 1, g = 0.5;
    void init (double l, double gain) { len = l; g = gain; r.init ((int) l + 40); }
    void clear() { r.clear(); }
    double run (double x, double mod = 0) { const double d = r.at (len + mod - 1); const double v = x + g * d; r.push (v); return d - g * v; }
};

// ---- PLATE: Dattorro's figure-eight tank (1997), times scaled from 29761 Hz
struct Plate
{
    double sr = 48000, k = 1, decay = 0.5, bwA = 0, dampA = 0, bwY = 0, dL = 0, dR = 0, ph = 0;
    AP in[4], mL, mR, aL, aR; Ring dl1, dl2, dr1, dr2;
    double s (double x) const { return x * k; }
    void init (double rate, double t60, double bandwidthHz, double dampHz)
    {
        sr = rate; k = sr / 29761.0;
        in[0].init (s (142), 0.75); in[1].init (s (107), 0.75); in[2].init (s (379), 0.625); in[3].init (s (277), 0.625);
        mL.init (s (672), -0.70); mR.init (s (908), -0.70); aL.init (s (1800), 0.5); aR.init (s (2656), 0.5);
        dl1.init ((int) s (4453)); dl2.init ((int) s (3720)); dr1.init ((int) s (4217)); dr2.init ((int) s (3163));
        const double half = (672 + 4453 + 1800 + 3720) / 29761.0;          // one side of the tank, seconds
        decay = std::pow (10.0, -3.0 * (half / 2) / t60);
        bwA = std::exp (-2 * kModesPi * bandwidthHz / sr); dampA = std::exp (-2 * kModesPi * dampHz / sr);
    }
    void clear() { for (auto* a : { &in[0], &in[1], &in[2], &in[3], &mL, &mR, &aL, &aR }) a->clear(); for (auto* r : { &dl1, &dl2, &dr1, &dr2 }) r->clear(); bwY = dL = dR = 0; }
    void run (double x, double& outL, double& outR)
    {
        bwY = x + bwA * (bwY - x);
        double v = bwY; for (auto& a : in) v = a.run (v);
        ph += 2 * kModesPi * 1.0 / sr; const double ex = 8 * k;
        // left half
        double l = v + decay * dr2.at (s (3163) - 1);
        l = mL.run (l, ex * std::sin (ph)); dl1.push (l);
        double l2 = dl1.at (s (4453) - 1); dL = l2 + dampA * (dL - l2); l2 = aL.run (dL * decay); dl2.push (l2);
        // right half
        double r = v + decay * dl2.at (s (3720) - 1);
        r = mR.run (r, ex * std::cos (ph * 0.87)); dr1.push (r);
        double r2 = dr1.at (s (4217) - 1); dR = r2 + dampA * (dR - r2); r2 = aR.run (dR * decay); dr2.push (r2);
        // output taps (from the paper)
        outL = 0.6 * (dr1.at (s (266)) + dr1.at (s (2974)) - aR.r.at (s (1913)) + dr2.at (s (1996)) - dl1.at (s (1990)) - aL.r.at (s (187)) - dl2.at (s (1066)));
        outR = 0.6 * (dl1.at (s (353)) + dl1.at (s (3627)) - aL.r.at (s (1228)) + dl2.at (s (2673)) - dr1.at (s (2111)) - aR.r.at (s (335)) - dr2.at (s (121)));
    }
};

// ---- SPRING: a delay loop through a chain of first-order allpasses (dispersion: the chirp), two springs for stereo.
// Tamed: fewer and gentler allpasses, the loop smeared by short diffusers so the chirps don't repeat like a flutter,
// and a non-chirping share of the tail. TWANG (0..1) sets how springy.
struct Spring
{
    struct One
    {
        std::vector<double> z; double a = 0.6, g = 0.8; Ring loop; double len = 1, lp = 0, lpA = 0, hp = 0, hpA = 0; AP smear[2];
        void init (double sr, double lenMs, double t60, double coef, int stages, int seed)
        {
            z.assign ((size_t) stages, 0.0); a = coef; len = lenMs * sr / 1000; loop.init ((int) len + 8);
            g = std::pow (10.0, -3.0 * (lenMs / 1000) / t60);
            lpA = std::exp (-2 * kModesPi * 3800 / sr); hpA = std::exp (-2 * kModesPi * 180 / sr);
            smear[0].init ((seed ? 3.7 : 4.3) * sr / 1000, 0.55); smear[1].init ((seed ? 9.1 : 7.9) * sr / 1000, 0.55);
        }
        void clear() { std::fill (z.begin(), z.end(), 0.0); loop.clear(); smear[0].clear(); smear[1].clear(); lp = hp = 0; }
        double run (double x)
        {
            double v = x + g * loop.at (len - 1);
            for (auto& s : z) { const double y = -a * v + s; s = v + a * y; v = y; }
            v = smear[1].run (smear[0].run (v));
            lp = v + lpA * (lp - v); v = lp;
            hp = v + hpA * (hp - v); const double out = v - hp;
            loop.push (std::tanh (out * 1.3) / 1.3);
            return out;
        }
    } a, b;
    void init (double sr, double t60, double twang = 0.35)
    {
        const int st = 12 + (int) (40 * twang);                    // 12..52 allpasses (the first version had 90)
        const double c = 0.35 + 0.25 * twang;                      // gentler coefficient: a shorter, softer chirp
        a.init (sr, 33.0, t60, c, st, 0); b.init (sr, 41.5, t60, c * 0.94, st, 1);
    }
    void clear() { a.clear(); b.clear(); }
    void run (double x, double& l, double& r) { const double p = a.run (x), q = b.run (x); l = 0.85 * p + 0.3 * q; r = 0.85 * q + 0.3 * p; }
};

// ---- GATED: every strong hit opens the gate for a fixed time, then it slams shut, whatever keeps playing (hats, sustained notes)
struct Gate
{
    double fast = 0, slow = 0, fA = 0, fR = 0, sA = 0, peak = 1e-4, pkR = 0, holdS = 0, cnt = 0, since = 1e9, g = 0, gA = 0, gR = 0, minGap = 0;
    void init (double sr, double holdMs)
    {
        fA = std::exp (-1.0 / (0.0005 * sr)); fR = std::exp (-1.0 / (0.012 * sr)); sA = std::exp (-1.0 / (0.040 * sr));
        pkR = std::exp (-1.0 / (1.5 * sr)); holdS = holdMs * sr / 1000; minGap = 0.07 * sr;
        gA = std::exp (-1.0 / (0.0005 * sr)); gR = std::exp (-1.0 / (0.010 * sr));
    }
    double run (double key)
    {
        const double x = std::abs (key);
        fast = x > fast ? x + fA * (fast - x) : x + fR * (fast - x);
        slow = fast + sA * (slow - fast);
        peak = std::max (fast, peak * pkR);
        since += 1;
        // a hit: the level jumps well above its recent average, and it's a strong one for this track
        // only the strong hits (kick, snare) open it, not the hats
        if (fast > 2.0 * slow && fast > 0.55 * peak && since > minGap) { cnt = holdS; since = 0; }
        else cnt = std::max (0.0, cnt - 1);
        const double t = cnt > 0 ? 1.0 : 0.0;
        g = t > g ? t + gA * (g - t) : t + gR * (g - t);
        return g;
    }
};

// ---- BLOOM: a slow, smeared build-up before the tail (long allpasses), and a soft octave shimmer in the loop
struct Bloom
{
    AP pre[4]; Ring sh; double ph = 0, sr = 48000;
    void init (double rate)
    {
        sr = rate; const double ms[4] = { 61, 97, 139, 211 };
        for (int i = 0; i < 4; ++i) pre[i].init (ms[i] * sr / 1000, 0.62);
        sh.init ((int) (0.12 * sr));
    }
    double swell (double x) { for (auto& a : pre) x = a.run (x); return x; }
    void clear() { for (auto& a : pre) a.clear(); sh.clear(); }
    // octave up: two read heads sweeping a 60 ms window at twice the speed, crossfaded
    double shimmer (double x)
    {
        sh.push (x);
        const double win = 0.06 * sr; ph += 1.0 / win; if (ph >= 1) ph -= 1;
        const double p2 = ph + 0.5 >= 1 ? ph - 0.5 : ph + 0.5;
        auto head = [&] (double p) { return sh.at (2 + (1 - p) * win) * std::sin (kModesPi * p); };
        return head (ph) + head (p2);
    }
};

// ---- rough walls: the scattered part of the reflections goes through a short diffuser (per ear)
struct Diffuser
{
    AP a[4];
    void init (double sr, double scale, int seed)
    {
        const double ms[2][4] = { { 4.7, 7.3, 11.1, 17.9 }, { 5.3, 8.1, 12.7, 16.3 } };
        for (int i = 0; i < 4; ++i) a[i].init (ms[seed & 1][i] * scale * sr / 1000, 0.62);
    }
    double run (double x) { for (auto& p : a) x = p.run (x); return x; }
};
