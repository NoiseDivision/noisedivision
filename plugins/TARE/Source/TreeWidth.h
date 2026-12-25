// Width by band with a phase floor. No JUCE: plain C++, shared by TARE (and later AZIMOTH and VITALS).
//
// Only the side is touched. The side is split into four bands by 24 dB/oct crossovers (Linkwitz-Riley), with the lower
// bands phase-matched to the upper ones, so the four add back to the side at its own level, only turned in phase near
// the crossovers; each band gets its own width. The middle passes untouched: a mono sound comes out identical to the
// bit, whatever the settings, and nothing a mono listener hears is ever phase-turned.
//
// The phase floor: for each band, the middle and the side are measured as they play. Left and right of a band agree
// as much as (M² - S²) / (M² + S²): widening a band raises its side and lowers that number, and at the floor its side
// gain is held back, so the band never goes further out of phase than the floor (0: left and right never oppose).
// Material that is already below the floor is brought up to it: the floor holds whatever comes in.
//
// Everything at unity and the floor off: the side passes as it is, bit for bit.
#pragma once
#include <algorithm>
#include <cmath>

namespace tw
{
static constexpr int kBands = 4;
static constexpr double kPi = 3.14159265358979323846;

struct Settings
{
    bool on = false;
    double xo[kBands - 1] = { 120.0, 700.0, 5000.0 };   // the crossovers, Hz
    double width[kBands] = { 1.0, 1.0, 1.0, 1.0 };     // 0 mono .. 1 as it is .. 2 twice the side
    double scale = 1.0;                                // the overall WIDTH, multiplies every band
    bool floorOn = true;
    double floor = 0.0;                                // the least agreement a band may have, -0.5 .. +0.5
};

// TREE: a narrow trunk (the lows mono), wide branches through the low mids and mids, a narrower tip on top
inline void treeShape (Settings& s) { s.xo[0] = 120; s.xo[1] = 700; s.xo[2] = 5000; s.width[0] = 0.0; s.width[1] = 1.15; s.width[2] = 1.3; s.width[3] = 1.0; s.floorOn = true; s.floor = 0.0; }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {};
    void set (double c0, double c1, double c2, double d0, double d1, double d2) { b0 = c0 / d0; b1 = c1 / d0; b2 = c2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
    void lowpass (double sr, double f)  { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double sr, double f) { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void allpass (double sr, double f)  { const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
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
    void reset() { for (auto& f : xo) f.reset(); for (auto& r : apLo) for (auto& f : r) f.reset(); for (int k = 0; k < kBands; ++k) { em[k] = es[k] = 0; g[k] = 1; } first = true; }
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
        unity = ! st.floorOn && st.scale == 1.0 && st.width[0] == 1.0 && st.width[1] == 1.0 && st.width[2] == 1.0 && st.width[3] == 1.0;
    }
    bool passes() const { return ! st.on || unity; }

    // one sample: the middle and the side in, the new side out (the middle is never changed)
    double process (double mid, double side)
    {
        double sb[kBands], mb[kBands];
        split (0, side, sb); split (1, mid, mb);
        double out = 0;
        for (int k = 0; k < kBands; ++k)
        {
            em[k] = eA * em[k] + (1 - eA) * mb[k] * mb[k]; es[k] = eA * es[k] + (1 - eA) * sb[k] * sb[k];
            double want = st.scale * st.width[k];
            if (st.floorOn && es[k] > 1.0e-14 && want * want * es[k] > k2 * em[k]) want = std::sqrt (k2 * em[k] / es[k]);
            if (first) g[k] = want; else g[k] = want < g[k] ? want + gDown * (g[k] - want) : want + gUp * (g[k] - want);
            held[k] = st.scale * st.width[k] - g[k];
            out += g[k] * sb[k];
        }
        first = false;
        return out;
    }
    // how much each band is being held back by the floor right now (in width, 0 = not at all), and its agreement
    double heldBack (int k) const { return std::max (0.0, held[k]); }
    double agreement (int k) const { const double s = g[k] * g[k] * es[k]; return em[k] + s > 1.0e-14 ? (em[k] - s) / (em[k] + s) : 1.0; }

private:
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
    double sr = 48000, eA = 0.999, gDown = 0.99, gUp = 0.999, k2 = 1;
    Settings st; bool unity = true, first = true;
    Crossover xo[kBands - 1]; Crossover apLo[kBands - 1][kBands - 1];   // (apLo[m][k]: band m through crossover k's allpass)
    double lastXo[kBands - 1] = { -1, -1, -1 };
    double em[kBands] = {}, es[kBands] = {}, g[kBands] = { 1, 1, 1, 1 }, held[kBands] = {};
};
}
