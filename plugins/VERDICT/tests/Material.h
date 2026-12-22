// Test material with known answers: melodies, bass lines, full mixes and drum loops, generated from a seed, with
// resonances and rings planted at known frequencies (and, for some, in known parts of the song only), and with the
// things most likely to fool the analysis: a drone held through the song, a note that keeps coming back.
#pragma once
#include <cmath>
#include <random>
#include <vector>

namespace material
{
static constexpr double kPi = 3.14159265358979323846;
struct Plant { double freq = 0, q = 0, gainDb = 0, from = 0, to = 0, effectDb = 0; bool ring = false; };   // effectDb: how much louder its band really got in this material
struct Case { std::vector<float> x; std::vector<Plant> plants; int type = 0; double seconds = 0; bool drone = false, ostinato = false; };

struct Rng { std::mt19937 g; explicit Rng (unsigned s) : g (s) {} double u (double a, double b) { return std::uniform_real_distribution<double> (a, b) (g); } int i (int a, int b) { return std::uniform_int_distribution<int> (a, b) (g); } bool p (double q) { return u (0, 1) < q; } double logu (double a, double b) { return std::exp (u (std::log (a), std::log (b))); } };

struct Peak                                                    // a bell boost (RBJ)
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double sr, double f, double q, double db) { const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al / A; b0 = (1 + al * A) / a0; b1 = -2 * std::cos (w) / a0; b2 = (1 - al * A) / a0; a1 = b1; a2 = (1 - al / A) / a0; }
    double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// a voice: a band-limited saw and pulse through a gentle low-pass, with an envelope and a little vibrato
struct Voice
{
    double sr = 48000, ph = 0, lp = 0, cut = 0.2, mix = 0.5, vibPh = 0, vibHz = 5, vibCents = 0;
    static double blep (double t, double dt) { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; }
    double tick (double hz)
    {
        vibPh += vibHz / sr; const double f = hz * std::pow (2.0, vibCents * std::sin (2 * kPi * vibPh) / 1200.0), dt = f / sr; ph += dt; if (ph >= 1) ph -= 1;
        double saw = 2 * ph - 1 - blep (ph, dt); double p2 = ph + 0.5; if (p2 >= 1) p2 -= 1; const double pulse = saw - (2 * p2 - 1 - blep (p2, dt));
        const double x = saw * (1 - mix) + pulse * mix; lp += cut * (x - lp); return lp;
    }
};

inline double noteHz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

// type: 0 melody, 1 bass, 2 full mix, 3 drums
inline Case make (unsigned seed, int type, double seconds, int forcePlants = -1, double sr = 48000.0)
{
    Rng r (seed * 7919u + (unsigned) type * 104729u + 17u); Case c; c.type = type; c.seconds = seconds; const int n = (int) (seconds * sr); c.x.assign ((size_t) n, 0.0f);
    static const int scale[7] = { 0, 2, 3, 5, 7, 8, 10 }; const int key = r.i (0, 11); const double bpm = r.u (84, 150), beat = 60.0 / bpm;
    auto deg = [&] (int d, int oct) { return 12 * oct + key + scale[((d % 7) + 7) % 7] + 12 * (d >= 0 ? d / 7 : -((6 - d) / 7)); };
    std::vector<double> dry ((size_t) n, 0.0); std::vector<int> hitAt;                       // sample positions of snare and tom hits

    auto line = [&] (int octave, double level, double minLen, double maxLen, int range, double restP, double vib, bool sung = false)
    {
        Peak fm[3]; static const double vowels[5][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 300, 870, 2240 }, { 530, 1840, 2480 }, { 570, 840, 2410 } }; const double person = r.u (0.9, 1.2);
        Voice v; v.sr = sr; v.cut = r.u (0.05, 0.5); v.mix = r.u (0, 0.8); v.vibCents = vib; v.vibHz = r.u (4.5, 6.5); int d = r.i (0, 6); double t = 0;
        while (t < seconds)
        {
            const double len = beat * (r.p (0.5) ? minLen : r.u (minLen, maxLen)); const bool rest = r.p (restP); d = std::clamp (d + r.i (-3, 3), -range, range); const double hz = noteHz (deg (d, octave));
            const int a = (int) (t * sr), z = std::min (n, (int) ((t + len) * sr));
            if (sung) { const int vw = r.i (0, 4); for (int k = 0; k < 3; ++k) fm[k].set (sr, vowels[vw][k] * person * r.u (0.95, 1.05), r.u (4, 9), r.u (8, 15)); }
            if (! rest) for (int i = a; i < z; ++i) { const double e = std::min (1.0, (i - a) / (0.008 * sr)) * std::min (1.0, (z - i) / (0.03 * sr)); double s = v.tick (hz); if (sung) s = 0.25 * fm[2].tick (fm[1].tick (fm[0].tick (s))); dry[(size_t) i] += level * e * s; }
            t += len;
        }
    };
    auto chords = [&] (double level)
    {
        Voice v[3]; for (auto& q : v) { q.sr = sr; q.cut = r.u (0.08, 0.4); q.mix = r.u (0, 0.6); } double t = 0; int root = 0;
        while (t < seconds)
        {
            const double len = beat * (r.p (0.6) ? 4 : 2); root = (root + r.i (1, 5)) % 7; const double hz[3] = { noteHz (deg (root, 4)), noteHz (deg (root + 2, 4)), noteHz (deg (root + 4, 4)) };
            const int a = (int) (t * sr), z = std::min (n, (int) ((t + len) * sr));
            for (int i = a; i < z; ++i) { const double e = std::min (1.0, (i - a) / (0.02 * sr)) * std::min (1.0, (z - i) / (0.05 * sr)); for (int k = 0; k < 3; ++k) dry[(size_t) i] += level * e * v[k].tick (hz[k]); }
            t += len;
        }
    };
    auto drums = [&] (double level, bool toms)
    {
        std::mt19937 ng (seed + 99); std::uniform_real_distribution<double> nz (-1, 1); const double sixteenth = beat / 4; const int steps = (int) (seconds / sixteenth);
        const double snTone = r.u (170, 230), kickLo = r.u (42, 58); double hp = 0; std::vector<int> pat (16, 0); for (int s = 0; s < 16; ++s) { if (s % 8 == 0 || (s == 10 && r.p (0.5))) pat[(size_t) s] |= 1; if (s % 8 == 4) pat[(size_t) s] |= 2; if (s % 2 == 0 || r.p (0.3)) pat[(size_t) s] |= 4; if (toms && (s == 13 || s == 15) && r.p (0.6)) pat[(size_t) s] |= 8; }
        const double tomHz = r.u (95, 160);
        for (int s = 0; s < steps; ++s)
        {
            const int a = (int) (s * sixteenth * sr), m = pat[(size_t) (s % 16)];
            if (m & 1) for (int i = 0; i < (int) (0.22 * sr) && a + i < n; ++i) { const double t = i / sr, f = kickLo + 110 * std::exp (-t * 38); dry[(size_t) (a + i)] += level * 1.2 * std::exp (-t * 14) * std::sin (2 * kPi * (kickLo * t + 110 / 38.0 * (1 - std::exp (-t * 38)))); (void) f; }
            if (m & 2) { hitAt.push_back (a); for (int i = 0; i < (int) (0.18 * sr) && a + i < n; ++i) { const double t = i / sr; dry[(size_t) (a + i)] += level * (0.8 * std::exp (-t * 26) * nz (ng) + 0.5 * std::exp (-t * 34) * std::sin (2 * kPi * snTone * t)); } }
            if (m & 4) for (int i = 0; i < (int) (0.05 * sr) && a + i < n; ++i) { const double t = i / sr, w = nz (ng); hp = 0.72 * (hp + w); dry[(size_t) (a + i)] += level * 0.32 * std::exp (-t * 90) * (w - hp * 0.35); }
            if (m & 8) { hitAt.push_back (a); for (int i = 0; i < (int) (0.3 * sr) && a + i < n; ++i) { const double t = i / sr; dry[(size_t) (a + i)] += level * 0.8 * std::exp (-t * 12) * std::sin (2 * kPi * tomHz * (t + 0.02 * (1 - std::exp (-t * 30)))) + level * 0.2 * std::exp (-t * 60) * nz (ng); } }
        }
    };

    if (type == 0) { const bool sung = r.p (0.6); line (r.i (4, 5), 0.3, 0.5, 2.0, 9, 0.12, sung || r.p (0.5) ? r.u (5, 25) : 0.0, sung); }
    if (type == 1) { line (r.i (2, 3), 0.4, 0.5, 2.0, 6, 0.1, 0.0); }
    if (type == 2) { chords (0.11); line (2, 0.28, 1.0, 2.0, 5, 0.05, 0.0); line (5, 0.14, 0.5, 2.0, 9, 0.25, r.u (0, 15), r.p (0.6)); drums (0.35, false); }
    if (type == 3) { drums (0.5, false); }
    {   // the top end: a cymbal wash on some bars, esses on a sung line, and a bed of hiss, all without any narrow peak of their own
        std::mt19937 ng (seed + 777); std::uniform_real_distribution<double> nz (-1, 1); Peak tilt; tilt.set (sr, r.u (6000, 10000), 0.7, r.u (4, 10));
        auto burst = [&] (double t0, double len, double lv, double lowHz) { const int a = (int) (t0 * sr), z = std::min (n, (int) ((t0 + len) * sr)); double hp = 0, lp = 0; const double k = 1 - std::exp (-2 * kPi * lowHz / sr); for (int i = a; i < z; ++i) { const double w = nz (ng); lp += k * (w - lp); hp = w - lp; const double t = (i - a) / sr; dry[(size_t) i] += lv * std::min (1.0, t / 0.004) * std::exp (-t * 4.6 / len) * tilt.tick (hp); } };
        if (type >= 2) for (double t = 0; t < seconds; t += beat * (r.p (0.5) ? 8 : 4)) if (r.p (0.7)) burst (t, r.u (0.8, 2.2), r.u (0.05, 0.14), r.u (2500, 5000));
        if (type == 0 || type == 2) for (double t = 0; t < seconds; t += beat * r.u (0.5, 3)) if (r.p (0.35)) burst (t, r.u (0.05, 0.13), r.u (0.03, 0.1), r.u (4000, 6500));
        const double hiss = std::pow (10.0, r.u (-66, -50) / 20.0); double lp = 0; for (int i = 0; i < n; ++i) { const double w = nz (ng); lp += 0.3 * (w - lp); dry[(size_t) i] += hiss * (w - lp); }
    }
    // the things that look like a resonance and are not
    if (type != 3 && r.p (0.4)) { c.drone = true; Voice v; v.sr = sr; v.cut = r.u (0.05, 0.3); v.mix = r.u (0, 0.5); const double hz = noteHz (deg (r.p (0.6) ? 0 : 4, r.i (3, 5))), lv = r.u (0.03, 0.09); for (int i = 0; i < n; ++i) dry[(size_t) i] += lv * v.tick (hz); }
    if (type != 3 && r.p (0.3)) { c.ostinato = true; Voice v; v.sr = sr; v.cut = r.u (0.1, 0.5); const double hz = noteHz (deg (r.i (0, 6), r.i (4, 5))), lv = r.u (0.08, 0.2), every = beat * (r.p (0.5) ? 1 : 0.5); for (double t = 0; t < seconds; t += every) { const int a = (int) (t * sr), z = std::min (n, a + (int) (every * 0.6 * sr)); for (int i = a; i < z; ++i) dry[(size_t) i] += lv * std::min (1.0, (i - a) / (0.004 * sr)) * std::min (1.0, (z - i) / (0.02 * sr)) * v.tick (hz); } }
    { std::mt19937 ng (seed + 5); std::normal_distribution<double> nz (0, 1); const double lv = std::pow (10.0, r.u (-78, -58) / 20.0); for (int i = 0; i < n; ++i) dry[(size_t) i] += lv * nz (ng); }

    // the plants
    const int count = forcePlants >= 0 ? forcePlants : (r.p (0.3) ? 0 : r.i (1, 3)); const double loHz[4] = { 180, 60, 70, 110 }, hiHz[4] = { 6000, 1200, 9000, 7000 };
    for (int k = 0; k < count; ++k)
    {
        const std::vector<double> before = dry; Plant p; p.ring = type == 3 && ! hitAt.empty() && r.p (0.6);
        const bool up = type != 1 && ! p.ring && r.p (0.4); const bool whistle = up && r.p (0.5); const bool metal = up && ! whistle && type >= 2 && r.p (0.5);      // ...and of the rest, on pieces with drums, half are a thin mode that rings at every hat      // four in ten sit between 4 and 12 kHz; half of those are a whistle of their own, not a boost
        for (int tries = 0; tries < 30; ++tries) { p.freq = p.ring ? r.logu (240, 1100) : up ? r.logu (4000, 12000) : r.logu (loHz[type], hiHz[type]); bool clash = false; for (auto& o : c.plants) if (std::abs (std::log2 (o.freq / p.freq)) < 0.25) clash = true; if (! clash) break; }
        p.q = r.u (9, 40); p.gainDb = r.u (6, 13); p.from = 0; p.to = seconds;
        if (! p.ring && seconds >= 40 && r.p (0.4)) { const double len = r.u (seconds * 0.25, seconds * 0.5); p.from = r.u (0, seconds - len); p.to = p.from + len; }
        if (whistle)
        {   // a whistle: a thin tone that sits there, a little unsteady, 18 to 34 dB below the loudest thing
            double pk0 = 1e-9; for (double v : dry) pk0 = std::max (pk0, std::abs (v)); const double lv = pk0 * std::pow (10.0, r.u (-34, -18) / 20.0), wob = r.u (0.2, 2.0), dep = r.u (0.0, 0.5), fmC = r.u (0, 6); double ph = 0, wp = r.u (0, 6.28); p.ring = true; p.q = 200; p.gainDb = 0;
            for (int i = (int) (p.from * sr); i < std::min (n, (int) (p.to * sr)); ++i) { const double t = i / sr, a = 1 - dep * (0.5 + 0.5 * std::sin (2 * kPi * wob * t + wp)); ph += 2 * kPi * p.freq * std::pow (2.0, fmC * std::sin (2 * kPi * 0.37 * t) / 1200.0) / sr; dry[(size_t) i] += lv * a * std::sin (ph) * std::min ({ 1.0, (i - p.from * sr) / (0.05 * sr), (p.to * sr - i) / (0.05 * sr) }); }
        }
        else if (metal)
        {   // a hat or cymbal sample with a mode of its own: the same thin tone at every hit, dying away
            double pk0 = 1e-9; for (double v : dry) pk0 = std::max (pk0, std::abs (v)); const double t60 = r.u (0.08, 0.5), lv = pk0 * std::pow (10.0, r.u (-30, -16) / 20.0), k60 = 6.908 / t60, every = beat * (r.p (0.5) ? 0.5 : 0.25); p.ring = true; p.q = 200; p.gainDb = 0;
            for (double t = p.from; t < p.to; t += every) { const int a = (int) (t * sr); for (int i = 0; i < (int) (t60 * 1.2 * sr) && a + i < n; ++i) { const double tt = i / sr; dry[(size_t) (a + i)] += lv * std::exp (-tt * k60) * std::sin (2 * kPi * p.freq * tt); } }
        }
        else if (p.ring)
        {   // a ring: a decaying tone that every snare or tom hit sets off
            const double t60 = r.u (0.35, 1.1), lv = 0.5 * std::pow (10.0, r.u (-14, -4) / 20.0), k60 = 6.908 / t60; p.q = kPi * p.freq * t60 / 6.908; p.gainDb = 0;
            for (int a : hitAt) { const double phs = r.u (0, 2 * kPi); for (int i = 0; i < (int) (t60 * 1.3 * sr) && a + i < n; ++i) { const double t = i / sr; dry[(size_t) (a + i)] += lv * std::exp (-t * k60) * std::sin (2 * kPi * p.freq * t + phs); } }
        }
        else
        {
            Peak f; f.set (sr, p.freq, p.q, p.gainDb); const int a = (int) (p.from * sr), z = (int) (p.to * sr), fade = (int) (0.05 * sr);
            for (int i = 0; i < n; ++i) { const double y = f.tick (dry[(size_t) i]); const double m = i < a || i >= z ? 0.0 : std::min ({ 1.0, (i - a) / (double) fade, (z - i) / (double) fade }); dry[(size_t) i] += m * (y - dry[(size_t) i]); }
        }
        {   // how much it really did: the energy in its own band, after against before
            auto band = [&] (const std::vector<double>& v) { const double w = 2 * kPi * p.freq / sr, q = std::min (30.0, std::max (6.0, p.q)), al = std::sin (w) / (2 * q), a0 = 1 + al, b0 = al / a0, a1 = -2 * std::cos (w) / a0, a2 = (1 - al) / a0; double z1 = 0, z2 = 0, e = 0; for (int i = (int) (p.from * sr); i < std::min (n, (int) (p.to * sr)); ++i) { const double x = v[(size_t) i], o = b0 * x + z1; z1 = -a1 * o + z2; z2 = -b0 * x - a2 * o; e += o * o; } return e; };
            p.effectDb = 10.0 * std::log10 ((band (dry) + 1e-18) / (band (before) + 1e-18));
        }
        c.plants.push_back (p);
    }
    double pk = 1e-9; for (double v : dry) pk = std::max (pk, std::abs (v)); const double g = 0.5 / pk; for (int i = 0; i < n; ++i) c.x[(size_t) i] = (float) (dry[(size_t) i] * g);
    return c;
}
}
