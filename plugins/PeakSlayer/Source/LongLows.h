#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace ps
{
// LONG LOWS (the clip band's way since 1.3): short tops, long lows.
// The clip band's lower edge (HPF) says where the lows end. The lows are not split off: a filter only measures how far
// the lows alone would reach over the ceiling, and a smooth look-ahead gain turns the whole sound down by that much,
// so a bass wave is lowered, not flattened. The clipper then takes what the tops still put over: short and fast.
// Nothing filters the sound itself, so under the ceiling it passes unchanged (no phase turn), and the clip lands on
// the sound's real peaks.
//   look-ahead 2 ms (the sound waits for the gain: latency), release 40 ms
//   the gain reaches its level exactly when the peak arrives: the smallest need in the look-ahead, averaged over it
//   (a straight ramp down that lands on the peak), then it lets go over the release
struct LongLows
{
    void prepare (double sampleRate, int channels)
    {
        sr = sampleRate;
        n = std::max (1, (int) std::lround (0.002 * sampleRate));
        rel = 1.0f - (float) std::exp (-1.0 / (0.040 * sampleRate));
        delay.assign ((size_t) std::max (1, channels), std::vector<float> ((size_t) n, 0.0f));
        lp.assign ((size_t) std::max (1, channels), Biquad {});
        avg.assign ((size_t) n, 1.0f);
        dqVal.assign ((size_t) n + 2, 1.0f); dqIdx.assign ((size_t) n + 2, 0);
        lowHz = -1.0;
        reset();
    }
    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& b : lp) b.z1 = b.z2 = 0.0;
        std::fill (avg.begin(), avg.end(), 1.0f);
        sum = (double) n; env = 1.0f; pos = 0; apos = 0; head = 0; count = 0; index = 0; gain = 1.0f;
    }
    int latency() const noexcept { return n; }

    // where the lows end (the HPF); a 2nd-order Butterworth low-pass, for measuring only
    void setLowsHz (double hz)
    {
        if (std::abs (hz - lowHz) < 0.01) return;
        lowHz = hz;
        const double w = 2.0 * 3.14159265358979323846 * std::min (hz, 0.45 * sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678);
        const double a0 = 1.0 + al;
        Biquad q; q.b0 = (1.0 - c) * 0.5 / a0; q.b1 = (1.0 - c) / a0; q.b2 = q.b0; q.a1 = -2.0 * c / a0; q.a2 = (1.0 - al) / a0;
        for (auto& b : lp) { const double z1 = b.z1, z2 = b.z2; b = q; b.z1 = z1; b.z2 = z2; }
    }

    // One sample, in place: x[ch] comes back delayed by the look-ahead (not turned down: the gain is returned, so the
    // caller can apply it where its dry and its wet part). drive: the gain the clipper will see (INPUT + CLIP);
    // ceiling: the clipper's line; active: false = the gain rests at 1 (the delay stays, so the latency doesn't move)
    float process (float* x, int numCh, float drive, float ceiling, bool active) noexcept
    {
        float lows = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            const double l = lp[(size_t) c].tick ((double) x[c]);
            lows = std::max (lows, (float) std::abs (l));
            float& slot = delay[(size_t) c][(size_t) pos];
            const float out = slot; slot = x[c]; x[c] = out;
        }
        if (++pos == n) pos = 0;
        const float reach = lows * drive;
        const float need = (active && reach > ceiling) ? ceiling / reach : 1.0f;
        env = std::min (need, env + (1.0f - env) * rel);
        // the smallest need over the last n + 1 samples (a running minimum)
        while (count > 0 && dqVal[(size_t) ((head + count - 1) % (n + 2))] >= env) --count;
        dqVal[(size_t) ((head + count) % (n + 2))] = env; dqIdx[(size_t) ((head + count) % (n + 2))] = index; ++count;
        while (dqIdx[(size_t) head] <= index - (n + 1)) { head = (head + 1) % (n + 2); --count; }
        const float m = dqVal[(size_t) head];
        ++index;
        // averaged over n: the ramp lands on the need as the peak leaves the delay
        sum += (double) m - (double) avg[(size_t) apos]; avg[(size_t) apos] = m; if (++apos == n) apos = 0;
        gain = (float) std::min (1.0, sum / (double) n);
        return gain;
    }
    float currentGain() const noexcept { return gain; }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double tick (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    double sr = 48000.0, lowHz = -1.0;
    int n = 96, pos = 0, apos = 0, head = 0, count = 0;
    long long index = 0;
    float rel = 0.0005f, env = 1.0f, gain = 1.0f;
    double sum = 96.0;
    std::vector<std::vector<float>> delay;
    std::vector<Biquad> lp;
    std::vector<float> avg, dqVal;
    std::vector<long long> dqIdx;
};
} // namespace ps
