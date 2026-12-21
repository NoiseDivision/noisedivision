#pragma once
// LEARN for THROW AUTO. The plugin listens to the track once while the song plays and notes, on the song's own timeline,
// where the singing starts and stops. After that it knows where every phrase ends before it gets there: the whole last
// word can be sent on time, breaths are never mistaken for an ending, and the echoes can stop as the next phrase begins.
#include <algorithm>
#include <cmath>
#include <cstring>

namespace recall
{
struct ThrowRun { double a = 0, b = 0, w = 0; };          // seconds in the song: sound from a to b; the last word starts at w

struct ThrowMap
{
    static constexpr int kMax = 1024;
    ThrowRun r[kMax]; int n = 0;

    int find (double t) const                              // the last run that has started by t, or -1
    {
        int lo = 0, hi = n - 1, at = -1;
        while (lo <= hi) { const int mid = (lo + hi) / 2; if (r[mid].a <= t) { at = mid; lo = mid + 1; } else hi = mid - 1; }
        return at;
    }
    bool ends (int j, double gap) const { return j >= 0 && j < n && (j == n - 1 || r[j + 1].a - r[j].b >= gap); }   // a phrase ends with run j
    int throws (double gap) const { int c = 0; for (int j = 0; j < n; ++j) if (ends (j, gap)) ++c; return c; }

    void sortAndClean()                                    // in song order; a stretch heard twice (a loop) is kept once
    {
        std::sort (r, r + n, [] (const ThrowRun& x, const ThrowRun& y) { return x.a < y.a; });
        int m = 0; for (int i = 0; i < n; ++i) if (m == 0 || r[i].a >= r[m - 1].b) r[m++] = r[i];
        n = m;
    }

    // The silences fall into two groups: breaths between words (short) and the ends of phrases (long). The gap that
    // separates them is put in the widest empty stretch between the two. Returns seconds, or 0 when there is too little to go on.
    double suggestGap() const
    {
        double g[kMax]; int m = 0;
        for (int i = 0; i + 1 < n; ++i) { const double d = r[i + 1].a - r[i].b; if (d >= 0.08 && d <= 2.0) g[m++] = d; }
        if (m < 3) return 0;
        std::sort (g, g + m);
        double best = 0, at = 0;
        for (int i = 0; i + 1 < m; ++i) if (g[i] <= 0.4 && g[i + 1] >= 0.2) { const double ratio = g[i + 1] / g[i]; if (ratio > best) { best = ratio; at = std::sqrt (g[i] * g[i + 1]); } }
        return best >= 1.5 ? std::min (0.6, std::max (0.1, at)) : 0;
    }

    // The sample in a block starting at t0 at which the echoes of the last throw should stop (30 ms ahead of the next phrase), or -1.
    int cutIndex (double t0, int count, double sr, double gap) const
    {
        const int k = find (t0 + 0.03) + 1;                                   // the next stretch of sound to begin
        if (k < 1 || k >= n || ! ends (k - 1, gap)) return -1;
        const double i = std::ceil ((r[k].a - 0.03 - t0) * sr);
        return i >= 0 && i < count ? (int) i : -1;
    }

    // One block of the song starting at t0: gate[i] is 1 over the last word of each phrase. Returns the sample at which the
    // echoes of the throw before should stop (30 ms ahead of the next phrase), or -1. 'ringing': a throw has ended and the next phrase has not begun.
    int fill (float* gate, int count, double t0, double sr, double gap, bool& ringing) const
    {
        int j = find (t0), cutAt = -1; const double dt = 1.0 / sr;
        ringing = ends (j, gap) && t0 > r[j].b;
        bool end = ends (j, gap);
        for (int i = 0; i < count; ++i)
        {
            const double t = t0 + i * dt;
            while (j + 1 < n && r[j + 1].a <= t) { ++j; end = ends (j, gap); }
            gate[i] = (end && t >= r[j].w - 0.006 && t <= r[j].b + 0.02) ? 1.0f : 0.0f;
            if (cutAt < 0 && end && j + 1 < n && t >= r[j + 1].a - 0.03 && t - dt < r[j + 1].a - 0.03) cutAt = i;
        }
        return cutAt;
    }
};

struct ThrowLearner
{
    static constexpr int kHist = 128;                      // 10 ms frames: the last 1.28 s
    double sr = 48000, env = 0, fast = 0, peak = 0, runStart = 0, lastOn = 0, next = -1; bool inRun = false;
    float hist[kHist] = {}; int histPos = 0, frameCount = 0; double frameMax = 0, frameEnd = 0;
    ThrowMap* out = nullptr;

    void begin (double sampleRate, ThrowMap& into) { sr = sampleRate; out = &into; out->n = 0; env = fast = peak = 0; inRun = false; next = -1; histPos = 0; frameCount = 0; frameMax = 0; std::memset (hist, 0, sizeof (hist)); }

    // key: the track, mono. t0: where this block is in the song, in seconds.
    void feed (const float* key, int count, double t0)
    {
        if (out == nullptr) return;
        if (next >= 0 && std::abs (t0 - next) > 0.05) close (lastOn);          // the song jumped: whatever was sounding ends there
        const double dt = 1.0 / sr; const int frameLen = std::max (1, (int) (0.01 * sr));
        for (int i = 0; i < count; ++i)
        {
            const double t = t0 + i * dt, a = std::abs ((double) key[i]);
            env += (a - env) * (a > env ? 1.0 / (0.004 * sr) : 1.0 / (0.03 * sr));                 // the same ear as the live detector
            fast += (a - fast) * (a > fast ? 1.0 / (0.002 * sr) : 1.0 / (0.008 * sr));             // a quicker one, to find the dip between two words
            peak = std::max (env, peak * (1.0 - 1.0 / (4.0 * sr)));
            frameMax = std::max (frameMax, fast);
            if (++frameCount >= frameLen) { hist[histPos] = (float) frameMax; histPos = (histPos + 1) % kHist; frameCount = 0; frameMax = 0; frameEnd = t; }
            const bool active = env > peak * 0.063 && env > 0.0006;
            if (active) { if (! inRun) { inRun = true; runStart = t; } lastOn = t; }
            else if (inRun && t - lastOn >= 0.04) close (lastOn);                                  // a closure shorter than 40 ms is inside a word
        }
        next = t0 + count * dt;
    }
    void end() { close (lastOn); }

private:
    void close (double endT)
    {
        if (! inRun) return;
        inRun = false;
        if (out->n >= ThrowMap::kMax || endT - runStart < 0.06) return;
        out->r[out->n++] = { runStart, endT, wordStart (endT) };
    }
    // Where the last word begins: the deepest dip in the level between 0.8 s and 0.2 s before the end, if there is a clear one
    // (8 dB under the average there); otherwise the last 0.6 s.
    double wordStart (double endT) const
    {
        const double len = endT - runStart; if (len < 0.3) return runStart;
        const double from = std::max (runStart, endT - 0.8), to = endT - 0.2;
        double minDb = 0, sum = 0, minT = 0; int cnt = 0;
        for (int k = 1; k < kHist; ++k)
        {
            const double t = frameEnd - (k - 1) * 0.01 - 0.005; if (t > to) continue; if (t < from) break;
            const double db = 20.0 * std::log10 (std::max (1.0e-6, (double) hist[(histPos - k + 2 * kHist) % kHist]));
            if (cnt == 0 || db < minDb) { minDb = db; minT = t; }
            sum += db; ++cnt;
        }
        if (cnt >= 4 && sum / cnt - minDb >= 8.0) return minT;
        return std::max (runStart, endT - 0.6);
    }
};
} // namespace recall
