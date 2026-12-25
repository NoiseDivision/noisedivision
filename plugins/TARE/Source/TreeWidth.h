// Width by band with a phase floor. No JUCE: plain C++, shared by TARE (and later AZIMOTH and VITALS).
//
// Only the side is touched, and only by a gentle EQ: one overall gain (the mids), a low shelf for the trunk, a wide bell
// for each of the low mids and the upper mids, and a high shelf for the top, their gains solved so each band sits at its width. No crossover sits in the sound itself, so the side is only
// turned in phase a little, near the splits, and only where the width changes; peaks of stereo material hardly move.
// The middle passes untouched: a mono sound comes out identical to the bit, whatever the settings.
//
// The phase floor: each band's middle and side are measured as they play (by a split used only for measuring). Left
// and right of a band agree as much as (M² - S²) / (M² + S²): widening a band raises its side and lowers that number,
// and at the floor that band's part of the EQ is held back, so the band never goes further out of phase than the
// floor (0: left and right never oppose). Material that is already below the floor is brought up to it.
//
// Everything at unity and the floor off: the side passes as it is, bit for bit.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>

namespace tw
{
static constexpr int kBands = 5;
static constexpr double kPi = 3.14159265358979323846;

struct Settings
{
    bool on = false;
    double xo[kBands - 1] = { 90.0, 500.0, 2000.0, 10000.0 };   // the crossovers, Hz
    double width[kBands] = { 1.0, 1.0, 1.0, 1.0, 1.0 };     // 0 (as narrow as it goes, -30 dB of side) .. 1 as it is .. 2 twice the side
    double scale = 1.0;                                // the overall WIDTH, multiplies every band
    bool floorOn = true;
    double floor = 0.0;                                // the least agreement a band may have, -0.5 .. +0.5
};

// TREE: the trunk narrow, the low mids open, the mids a little narrower, the upper mids open again, the top closed
inline void treeShape (Settings& s) { s.xo[0] = 90; s.xo[1] = 500; s.xo[2] = 2000; s.xo[3] = 10000; s.width[0] = 0.5; s.width[1] = 1.2; s.width[2] = 1.0; s.width[3] = 1.25; s.width[4] = 0.25; s.floorOn = true; s.floor = 0.0; }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {};
    void set (double c0, double c1, double c2, double d0, double d1, double d2) { b0 = c0 / d0; b1 = c1 / d0; b2 = c2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
    void lowpass (double sr, double f)  { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double sr, double f) { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void allpass (double sr, double f)  { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    // RBJ shelves, slope S (0.7: gentle, no bump), and bells
    void shelf (double sr, double f, double db, bool high, double S = 0.7)
    {   const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / sr, c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2), r = 2 * std::sqrt (A) * al;
        if (high) set (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r), (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
        else      set (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r), (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r); }
    void bell (double sr, double f, double db, double q)
    {   const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    double run (int ch, double x) { const double y = b0 * x + z1[ch]; z1[ch] = b1 * x - a1 * y + z2[ch]; z2[ch] = b2 * x - a2 * y; return y; }
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

struct Crossover   // Linkwitz-Riley 24 dB/oct at f, and the allpass that matches its phase (LP + HP)
{
    Biquad lp1, lp2, hp1, hp2, ap; double f = -1;
    void design (double sr, double fr) { f = std::min (fr, sr * 0.45); lp1.lowpass (sr, f); lp2.lowpass (sr, f); hp1.highpass (sr, f); hp2.highpass (sr, f); ap.allpass (sr, f); }
    void reset() { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); ap.reset(); }
};

class Engine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate; eA = std::exp (-1.0 / (0.030 * sr)); gDown = std::exp (-1.0 / (0.004 * sr)); gUp = std::exp (-1.0 / (0.150 * sr));
        for (auto& x : lastXo) x = -1; reset();
    }
    void reset() { for (auto& f : step) f.reset(); for (auto& f : xo) f.reset(); for (auto& r : apLo) for (auto& f : r) f.reset(); for (int k = 0; k < kBands; ++k) { em[k] = es[k] = 0; g[k] = 1; } first = true; }
    void set (const Settings& s)
    {
        st = s;
        double prev = 20.0;
        for (int k = 0; k < kBands - 1; ++k)
        {
            st.xo[k] = std::clamp (st.xo[k], prev * 1.5, sr * 0.4); prev = st.xo[k];
            if (st.xo[k] != lastXo[k]) { xo[k].design (sr, st.xo[k]); for (int m = 0; m < kBands - 1; ++m) apLo[m][k].design (sr, st.xo[k]); lastXo[k] = st.xo[k]; }
        }
        for (auto& w : st.width) w = std::clamp (w, 0.0, 2.0);
        st.scale = std::clamp (st.scale, 0.0, 2.0); st.floor = std::clamp (st.floor, -0.5, 0.5);
        k2 = (1 - st.floor) / (1 + st.floor);    // the most side energy a band may have against its middle, S² / M²
        // where each band's width is aimed: the middle of each inner band (in octaves), an octave below the first split, and over the top
        centre[0] = st.xo[0] * 0.5; for (int k = 1; k < kBands - 1; ++k) centre[k] = std::sqrt (st.xo[k - 1] * st.xo[k]); centre[kBands - 1] = std::min (st.xo[kBands - 2] * 1.6, sr * 0.45);
        prepareSolve();
        unity = ! st.floorOn && st.scale == 1.0 && std::all_of (st.width, st.width + kBands, [] (double w) { return w == 1.0; });
    }
    bool passes() const { return ! st.on || unity; }

    // one sample: the middle and the side in, the new side out (the middle is never changed)
    double process (double mid, double side)
    {
        double sb[kBands], mb[kBands];
        split (0, side, sb); split (1, mid, mb);      // for measuring only
        for (int k = 0; k < kBands; ++k)
        {
            em[k] = eA * em[k] + (1 - eA) * mb[k] * mb[k]; es[k] = eA * es[k] + (1 - eA) * sb[k] * sb[k];
            double want = st.scale * st.width[k];
            if (st.floorOn && es[k] > 1.0e-14 && want * want * es[k] > k2 * em[k]) want = std::sqrt (k2 * em[k] / es[k]);
            if (first) g[k] = want; else g[k] = want < g[k] ? want + gDown * (g[k] - want) : want + gUp * (g[k] - want);
            held[k] = st.scale * st.width[k] - g[k];
        }
        if (first || --tick <= 0) { tick = 16; design(); }    // the EQ follows the gains, every 16 samples
        first = false;
        double y = base * side;
        for (int k = 0; k < kBands - 1; ++k) y = step[k].run (0, y);
        return y;
    }
    // how much each band is being held back by the floor right now (in width, 0 = not at all), and its agreement
    double heldBack (int k) const { return std::max (0.0, held[k]); }
    // the side gain this EQ makes at a frequency (for tests and drawing): from the shelves' own responses
    double gainAt (double f) const { double m = base; const double w = 2 * kPi * f / sr; const std::complex<double> z = std::polar (1.0, -w), z2 = z * z;
        for (const auto& b : step) m *= std::abs ((b.b0 + b.b1 * z + b.b2 * z2) / (1.0 + b.a1 * z + b.a2 * z2)); return m; }
    double agreement (int k) const { const double s = g[k] * g[k] * es[k]; return em[k] + s > 1.0e-14 ? (em[k] - s) / (em[k] + s) : 1.0; }

private:
    static double dbOf (double w) { return 20.0 * std::log10 (std::max (w, kMinWidth)); }
    void design()
    {   // the middle band (2) sets the overall gain; a shelf makes the trunk and one the top, a wide bell each open zone. They
        // overlap, so their gains are solved for: in dB each shelf adds close to a fixed shape times its gain, so a 5 x 5
        // system (worked out when the splits move) gives the gains that put every band on its width at its centre, and
        // two rounds against the real response take out what is left
        double want[kBands], u[kBands]; for (int k = 0; k < kBands; ++k) want[k] = dbOf (g[k]);
        solve (want, u);
        for (int it = 0; it < 2; ++it)
        {   build (u); double e[kBands], du[kBands];
            for (int k = 0; k < kBands; ++k) e[k] = want[k] - 20.0 * std::log10 (std::max (1.0e-9, gainAt (centre[k])));
            solve (e, du); for (int k = 0; k < kBands; ++k) u[k] += du[k];
        }
        build (u);
    }
    // u: the overall gain (the mids), the trunk's shelf, the low-mid bell, the upper-mid bell, the top's shelf; all in dB
    void section (Biquad& b, int j, double db) const
    {   if (j == 0) b.shelf (sr, st.xo[0], db, false);
        else if (j == 1) b.bell (sr, centre[1], db, qOf (st.xo[1] / st.xo[0]));
        else if (j == 2) b.bell (sr, centre[3], db, qOf (st.xo[3] / st.xo[2]));
        else b.shelf (sr, st.xo[3], db, true); }
    static double qOf (double ratio) { const double n = std::log2 (std::max (ratio, 1.5)), p = std::pow (2.0, n); return std::sqrt (p) / (p - 1); }   // a bell as wide as its band
    void build (const double* u)
    {   base = std::pow (10.0, u[0] / 20.0);
        for (int j = 0; j < kBands - 1; ++j) section (step[j], j, u[j + 1]);
    }
    void solve (const double* rhs, double* u) const { for (int r = 0; r < kBands; ++r) { u[r] = 0; for (int c = 0; c < kBands; ++c) u[r] += inv[r][c] * rhs[c]; } }
    void prepareSolve()
    {   // each shelf's shape at the band centres, for a 6 dB step, as a fraction of the step
        double m[kBands][kBands];
        for (int k = 0; k < kBands; ++k) m[k][0] = 1.0;
        for (int j = 0; j < kBands - 1; ++j)
        {   Biquad b; section (b, j, 6.0); const double w0 = 2 * kPi / sr;
            for (int k = 0; k < kBands; ++k) { const std::complex<double> z = std::polar (1.0, -w0 * centre[k]), z2 = z * z;
                m[k][j + 1] = 20.0 * std::log10 (std::abs ((b.b0 + b.b1 * z + b.b2 * z2) / (1.0 + b.a1 * z + b.a2 * z2))) / 6.0; }
        }
        // invert (Gauss-Jordan with pivoting)
        double a[kBands][2 * kBands];
        for (int r = 0; r < kBands; ++r) for (int c = 0; c < 2 * kBands; ++c) a[r][c] = c < kBands ? m[r][c] : (c - kBands == r ? 1.0 : 0.0);
        for (int c = 0; c < kBands; ++c)
        {   int p = c; for (int r = c + 1; r < kBands; ++r) if (std::abs (a[r][c]) > std::abs (a[p][c])) p = r;
            for (int x = 0; x < 2 * kBands; ++x) std::swap (a[c][x], a[p][x]);
            const double d = a[c][c]; for (int x = 0; x < 2 * kBands; ++x) a[c][x] /= d;
            for (int r = 0; r < kBands; ++r) if (r != c) { const double f = a[r][c]; for (int x = 0; x < 2 * kBands; ++x) a[r][x] -= f * a[c][x]; }
        }
        for (int r = 0; r < kBands; ++r) for (int c = 0; c < kBands; ++c) inv[r][c] = a[r][kBands + c];
    }
    void split (int ch, double x, double* b)
    {   // band 0 = the lows, band 3 = the top. Each crossover splits what is above the last one; a band below a crossover
        // goes through that crossover's allpass too, so the four bands are all turned alike and add back at the side's level
        double rest = x;
        for (int k = 0; k < kBands - 1; ++k)
        {
            const double lo = xo[k].lp2.run (ch, xo[k].lp1.run (ch, rest)), hi = xo[k].hp2.run (ch, xo[k].hp1.run (ch, rest));
            b[k] = lo; rest = hi;
            for (int m = 0; m < k; ++m) b[m] = apLo[m][k].ap.run (ch, b[m]);
        }
        b[kBands - 1] = rest;
    }
    static constexpr double kMinWidth = 0.0316;    // -30 dB of side: the narrowest a band goes
    Biquad step[kBands - 1]; double base = 1, centre[kBands] = { 45, 212, 1000, 4472, 16000 }, inv[kBands][kBands] = {}; int tick = 0;
    double sr = 48000, eA = 0.999, gDown = 0.99, gUp = 0.999, k2 = 1;
    Settings st; bool unity = true, first = true;
    Crossover xo[kBands - 1]; Crossover apLo[kBands - 1][kBands - 1];   // (apLo[m][k]: band m through crossover k's allpass)
    double lastXo[kBands - 1] = { -1, -1, -1, -1 };
    double em[kBands] = {}, es[kBands] = {}, g[kBands] = { 1, 1, 1, 1, 1 }, held[kBands] = {};
};

// PEAK: how much a stage raises the true peak. The true peak (4x oversampled, as loudness meters read it) of what goes in
// and of what comes out, each the highest over the last 10 s, and the difference in dB. It covers everything the stage
// does, the width it adds as well as any phase it turns; a rise of a few tenths is what a gentle EQ costs.
class PeakChange
{
public:
    void prepare (double sampleRate)
    {
        hop = std::max (1, (int) std::lround (0.1 * sampleRate));
        for (int ph = 0; ph < 4; ++ph) for (int k = 0; k < kTaps; ++k)
        {   const double x = (k - kTaps / 2 + 1) - ph / 4.0, s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
            const double w = 0.5 + 0.5 * std::cos (kPi * x / (kTaps / 2 + 0.5)); h[ph][k] = s * w; }
        reset();
    }
    void reset() { for (auto& c : hist) for (auto& v : c) v = 0; pos = 0; cnt = 0; blkIn = blkOut = 0; for (auto& v : ringIn) v = 0; for (auto& v : ringOut) v = 0; rp = 0; filled = 0; }
    void push (double inL, double inR, double outL, double outR)
    {
        const double x[4] = { inL, inR, outL, outR };
        for (int c = 0; c < 4; ++c) hist[c][pos] = hist[c][pos + kTaps] = x[c];
        pos = (pos + 1) % kTaps;
        for (int c = 0; c < 4; ++c)
        {   const double* s = &hist[c][pos]; double pk = 0;
            for (int ph = 0; ph < 4; ++ph) { double y = 0; for (int k = 0; k < kTaps; ++k) y += h[ph][k] * s[k]; pk = std::max (pk, std::abs (y)); }
            if (c < 2) blkIn = std::max (blkIn, pk); else blkOut = std::max (blkOut, pk); }
        if (++cnt >= hop) { ringIn[rp] = blkIn; ringOut[rp] = blkOut; rp = (rp + 1) % kRing; filled = std::min (filled + 1, kRing); cnt = 0; blkIn = blkOut = 0; }
    }
    // the rise in dB over the last 10 s; ok is false until there has been something to measure
    double change (bool& ok) const
    {   double a = 0, b = 0; for (int i = 0; i < filled; ++i) { a = std::max (a, ringIn[i]); b = std::max (b, ringOut[i]); }
        ok = filled > 0 && a > 1.0e-4; return ok ? 20.0 * std::log10 (std::max (b, 1.0e-9) / a) : 0.0; }
private:
    static constexpr int kTaps = 16, kRing = 100;
    double h[4][kTaps] = {}, hist[4][2 * kTaps] = {}, ringIn[kRing] = {}, ringOut[kRing] = {}, blkIn = 0, blkOut = 0;
    int pos = 0, cnt = 0, hop = 4800, rp = 0, filled = 0;
};
}
