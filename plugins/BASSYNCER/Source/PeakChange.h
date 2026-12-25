// PEAK: the meter behind the PEAK readouts. No JUCE: plain C++. Every plugin that shows a PEAK readout carries the same
// copy of this file.
//
// PeakWindow: the true peak of a stereo signal (4x oversampled, as loudness meters read it) and its loudness (K-weighted,
// as in ITU-R BS.1770), both over the last 10 s, kept as a ring of 100 ms blocks.
// PeakChange: two of them, in step: what comes out of a stage, and what went in carrying the same gain the output has
// around each moment (over 16 ms centred on it), so that a stage that only rides the level, however fast (ducking, a compressor's
// gain), matches it exactly. For every 100 ms it compares how high the peaks stand over the loudness (the crest, in dB),
// and change() is the average over the last 10 s, weighted by how loud each 100 ms was: the peaks a stage adds to the
// shape of the wave. A level change, an EQ boost, the loudness that width adds and ducking leave it near 0; peaks raised
// by a phase turn, a resonance or saturation show. (Clipping and limiting flatten the wave, so they read below 0.)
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
        done = false;
        if (++cnt >= hop)
        {
            lastPk = blkPk; lastMs = blkMs / cnt; done = true;
            ringPk[rp] = blkPk; ringMs[rp] = blkMs / cnt; rp = (rp + 1) % kRing; filled = std::min (filled + 1, kRing); cnt = 0; blkPk = blkMs = 0;
            for (auto& c : z) for (auto& v : c) if (std::abs (v) < 1.0e-30) v = 0;
        }
    }
    bool any() const { return filled > 0; }
    bool blockDone() const { return done; }                     // a 100 ms block ended with the last push
    double blockPeak() const { return lastPk; }                 // its true peak (linear) and K-weighted mean square
    double blockEnergy() const { return lastMs; }
    double peak() const { double a = 0; for (int i = 0; i < filled; ++i) a = std::max (a, ringPk[i]); return a; }                     // linear
    double energy() const { double a = 0; for (int i = 0; i < filled; ++i) a += ringMs[i]; return filled > 0 ? a / filled : 0.0; }     // K-weighted mean square

private:
    static constexpr int kTaps = 16, kRing = 100;
    float h[4][kTaps] = {}, hist[2][2 * kTaps] = {};
    double ks[5] = {}, kh[5] = {}, z[2][4] = {}, ringPk[kRing] = {}, ringMs[kRing] = {}, blkPk = 0, blkMs = 0;
    int pos = 0, cnt = 0, hop = 4800, rp = 0, filled = 0;
    double lastPk = 0, lastMs = 0; bool done = false;
};

class PeakChange
{
public:
    void prepare (double sampleRate)
    {
        a.prepare (sampleRate); b.prepare (sampleRate);
        half = std::clamp ((int) std::lround (0.008 * sampleRate), 1, kMaxHalf);     // the gain is taken over 8 ms each side
        reset();
    }
    void reset()
    {
        a.reset(); b.reset(); for (auto& v : d) v = 0; for (auto& v : w) v = 0; rp = filled = 0;
        for (auto& v : buf) for (auto& x : v) x = 0;
        for (auto& v : eIn) v = 0;
        for (auto& v : eOut) v = 0;
        pos = 0; si = so = 0; count = 0;
    }
    void push (double inL, double inR, double outL, double outR)
    {
        // the gain the output has against the input, over a window centred on the sample half a window back
        const int n = 2 * half + 1;
        const double ei = inL * inL + inR * inR, eo = outL * outL + outR * outR;
        si += ei - eIn[pos]; so += eo - eOut[pos]; eIn[pos] = ei; eOut[pos] = eo;
        buf[0][pos] = inL; buf[1][pos] = inR; buf[2][pos] = outL; buf[3][pos] = outR;
        const int c = (pos - half + n) % n;
        pos = (pos + 1) % n;
        if (++count < n) return;
        if (count > 1 << 30) count = n;
        if (count % (n * 256) == 0) { si = so = 0; for (int k = 0; k < n; ++k) { si += eIn[k]; so += eOut[k]; } }   // (rounding never builds up)
        if (si < 1.0e-24) si = 0;
        if (so < 1.0e-24) so = 0;
        const double g = si > 1.0e-14 ? std::sqrt (so / si) : 1.0;
        a.push (g * buf[0][c], g * buf[1][c]); b.push (buf[2][c], buf[3][c]);
        if (a.blockDone())
        {   // this 100 ms: the crest coming out against the crest going in (only when both carry sound)
            const double pa = a.blockPeak(), pb = b.blockPeak(), ea = a.blockEnergy(), eb = b.blockEnergy();
            const bool live = pa > 1.0e-6 && ea > 1.0e-12 && pb > 1.0e-6 && eb > 1.0e-12;
            d[rp] = live ? 20.0 * std::log10 (pb / pa) - 10.0 * std::log10 (eb / ea) : 0.0; w[rp] = live ? eb : 0.0;
            rp = (rp + 1) % kRing; filled = std::min (filled + 1, kRing);
        }
    }
    // the peaks added to the shape of the wave (dB, last 10 s); ok is false until a block with sound has been measured
    double change (bool& ok) const
    {
        double sw = 0, sd = 0; for (int i = 0; i < filled; ++i) { sw += w[i]; sd += w[i] * d[i]; }
        ok = sw > 0; return ok ? sd / sw : 0.0;
    }

private:
    static constexpr int kRing = 100, kMaxHalf = 1600;
    PeakWindow a, b; double d[kRing] = {}, w[kRing] = {};
    double buf[4][2 * kMaxHalf + 1] = {}, eIn[2 * kMaxHalf + 1] = {}, eOut[2 * kMaxHalf + 1] = {}, si = 0, so = 0;
    int rp = 0, filled = 0, half = 384, pos = 0, count = 0;
};
}
