// PEAK: true-peak meters for the PEAK readouts. No JUCE: plain C++. Every plugin that shows a PEAK readout carries the
// same copy of this file.
//
// TruePeak10: the true peak of a stereo signal (4x oversampled, as loudness meters read it), the highest over the last
// 10 s, kept as a ring of 100 ms blocks.
// PeakChange: two of them, what goes into a stage and what comes out, and the rise in dB between them. It counts
// everything the stage does: the width it adds and the level it changes as well as any phase it turns, so a stage puts
// it where its level controls cannot move it.
#pragma once
#include <algorithm>
#include <cmath>

namespace nd
{
class TruePeak10
{
public:
    void prepare (double sampleRate)
    {
        hop = std::max (1, (int) std::lround (0.1 * sampleRate));
        const double pi = 3.14159265358979323846;
        for (int ph = 0; ph < 4; ++ph)
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (k - kTaps / 2 + 1) - ph / 4.0, s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
                h[ph][k] = (float) (s * (0.5 + 0.5 * std::cos (pi * x / (kTaps / 2 + 0.5))));
            }
        reset();
    }
    void reset()
    {
        for (auto& c : hist) for (auto& v : c) v = 0;
        for (auto& v : ring) v = 0;
        pos = cnt = rp = filled = 0; blk = 0;
    }
    void push (double l, double r)
    {
        const double x[2] = { l, r };
        for (int c = 0; c < 2; ++c) hist[c][pos] = hist[c][pos + kTaps] = (float) x[c];
        pos = (pos + 1) % kTaps;
        for (int c = 0; c < 2; ++c)
        {
            const float* s = &hist[c][pos];
            blk = std::max (blk, (double) std::abs (s[kTaps / 2 - 1]));       // the sample itself; the three points between come from the filter
            for (int ph = 1; ph < 4; ++ph) { float y = 0; for (int k = 0; k < kTaps; ++k) y += h[ph][k] * s[k]; blk = std::max (blk, (double) std::abs (y)); }
        }
        if (++cnt >= hop) { ring[rp] = blk; rp = (rp + 1) % kRing; filled = std::min (filled + 1, kRing); cnt = 0; blk = 0; }
    }
    // the highest true peak of the last 10 s, linear (0 until the first 100 ms have gone by)
    double highest() const { double a = 0; for (int i = 0; i < filled; ++i) a = std::max (a, ring[i]); return a; }
    bool any() const { return filled > 0; }

private:
    static constexpr int kTaps = 16, kRing = 100;
    float h[4][kTaps] = {}, hist[2][2 * kTaps] = {}; double ring[kRing] = {}, blk = 0;
    int pos = 0, cnt = 0, hop = 4800, rp = 0, filled = 0;
};

class PeakChange
{
public:
    void prepare (double sampleRate) { a.prepare (sampleRate); b.prepare (sampleRate); }
    void reset() { a.reset(); b.reset(); }
    void push (double inL, double inR, double outL, double outR) { a.push (inL, inR); b.push (outL, outR); }
    // the rise in dB over the last 10 s; ok is false until there has been something to measure
    double change (bool& ok) const
    {
        const double x = a.highest(), y = b.highest();
        ok = a.any() && x > 1.0e-4;
        return ok ? 20.0 * std::log10 (std::max (y, 1.0e-9) / x) : 0.0;
    }

private:
    TruePeak10 a, b;
};
}
