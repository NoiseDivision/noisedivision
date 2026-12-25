// PEAK: the meter behind the PEAK readouts. No JUCE: plain C++. Every plugin that shows a PEAK readout carries the same
// copy of this file.
//
// PeakWindow: the true peak of a stereo signal (4x oversampled, as loudness meters read it) and its loudness (K-weighted,
// as in ITU-R BS.1770), both over the last 10 s, kept as a ring of 100 ms blocks.
// PeakChange: two of them, what goes into a stage and what comes out. change() is how much higher the peaks stand over
// the loudness coming out than going in, in dB: the peaks a stage adds at the same loudness. A level change, an EQ boost
// or the loudness that width adds leave it near 0; peaks raised by a phase turn, a resonance or a transient push show.
// (Clipping and limiting take peaks off against the loudness, so they read below 0.)
#pragma once
#include <algorithm>
#include <cmath>

namespace nd
{
class PeakWindow
{
public:
    void prepare (double sampleRate)
    {
        const double pi = 3.14159265358979323846;
        hop = std::max (1, (int) std::lround (0.1 * sampleRate));
        for (int ph = 0; ph < 4; ++ph)
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (k - kTaps / 2 + 1) - ph / 4.0, s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
                h[ph][k] = (float) (s * (0.5 + 0.5 * std::cos (pi * x / (kTaps / 2 + 0.5))));
            }
        {   // K-weighting: the high shelf and the high-pass of BS.1770, for this sample rate
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sampleRate), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
            ks[0] = (Vh + Vb * K / Q + K * K) / a0; ks[1] = 2 * (K * K - Vh) / a0; ks[2] = (Vh - Vb * K / Q + K * K) / a0; ks[3] = 2 * (K * K - 1) / a0; ks[4] = (1 - K / Q + K * K) / a0;
        }
        {   const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (pi * f0 / sampleRate), a0 = 1 + K / Q + K * K;
            kh[0] = 1; kh[1] = -2; kh[2] = 1; kh[3] = 2 * (K * K - 1) / a0; kh[4] = (1 - K / Q + K * K) / a0;
        }
        reset();
    }
    void reset()
    {
        for (auto& c : hist) for (auto& v : c) v = 0;
        for (auto& v : ringPk) v = 0;
        for (auto& v : ringMs) v = 0;
        for (auto& c : z) for (auto& v : c) v = 0;
        pos = cnt = rp = filled = 0; blkPk = blkMs = 0;
    }
    void push (double l, double r)
    {
        const double x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            hist[c][pos] = hist[c][pos + kTaps] = (float) x[c];
            // loudness: K-weighted energy (two biquads, transposed direct form II)
            const double y = ks[0] * x[c] + z[c][0]; z[c][0] = ks[1] * x[c] - ks[3] * y + z[c][1]; z[c][1] = ks[2] * x[c] - ks[4] * y;
            const double w = kh[0] * y + z[c][2]; z[c][2] = kh[1] * y - kh[3] * w + z[c][3]; z[c][3] = kh[2] * y - kh[4] * w;
            blkMs += w * w;
        }
        pos = (pos + 1) % kTaps;
        for (int c = 0; c < 2; ++c)
        {
            const float* s = &hist[c][pos];
            blkPk = std::max (blkPk, (double) std::abs (s[kTaps / 2 - 1]));      // the sample itself; the three points between come from the filter
            for (int ph = 1; ph < 4; ++ph) { float y = 0; for (int k = 0; k < kTaps; ++k) y += h[ph][k] * s[k]; blkPk = std::max (blkPk, (double) std::abs (y)); }
        }
        if (++cnt >= hop)
        {
            ringPk[rp] = blkPk; ringMs[rp] = blkMs / cnt; rp = (rp + 1) % kRing; filled = std::min (filled + 1, kRing); cnt = 0; blkPk = blkMs = 0;
            for (auto& c : z) for (auto& v : c) if (std::abs (v) < 1.0e-30) v = 0;
        }
    }
    bool any() const { return filled > 0; }
    double peak() const { double a = 0; for (int i = 0; i < filled; ++i) a = std::max (a, ringPk[i]); return a; }                     // linear
    double energy() const { double a = 0; for (int i = 0; i < filled; ++i) a += ringMs[i]; return filled > 0 ? a / filled : 0.0; }     // K-weighted mean square

private:
    static constexpr int kTaps = 16, kRing = 100;
    float h[4][kTaps] = {}, hist[2][2 * kTaps] = {};
    double ks[5] = {}, kh[5] = {}, z[2][4] = {}, ringPk[kRing] = {}, ringMs[kRing] = {}, blkPk = 0, blkMs = 0;
    int pos = 0, cnt = 0, hop = 4800, rp = 0, filled = 0;
};

class PeakChange
{
public:
    void prepare (double sampleRate) { a.prepare (sampleRate); b.prepare (sampleRate); }
    void reset() { a.reset(); b.reset(); }
    void push (double inL, double inR, double outL, double outR) { a.push (inL, inR); b.push (outL, outR); }
    // how much higher the peaks stand over the loudness coming out than going in (dB, last 10 s); ok is false until there
    // has been something to measure on both sides
    double change (bool& ok) const
    {
        const double pa = a.peak(), pb = b.peak(), ea = a.energy(), eb = b.energy();
        ok = a.any() && pa > 1.0e-4 && ea > 1.0e-10 && eb > 1.0e-12;
        return ok ? 20.0 * std::log10 (std::max (pb, 1.0e-9) / pa) - 10.0 * std::log10 (eb / ea) : 0.0;
    }

private:
    PeakWindow a, b;
};
}
