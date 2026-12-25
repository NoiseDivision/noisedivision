#pragma once
// STITCH: surgical inter-sample peak repair. No limiter: the sound passes through untouched, bit for bit, except at the
// few places where a peak between the samples (a true peak, found by 8x interpolation) would go over CEILING. There, and
// only there, the samples around it are turned down by a short smooth dip (LENGTH), just as deep as that one peak needs.
// No release, no gain riding, nothing between the fixes.
// Two more passes catch what a first dip may leave (a dip itself bends the waveform a little between the samples).
// Linked (the default): both sides get the same dip, so the stereo image never moves. Latency: three passes of look-ahead
// (about 3 ms at the default LENGTH). Plain C++: allocates in prepare() only.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace stc
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kPhases = 8;            // 8x: the points between two samples that are checked
constexpr int kTaps = 64;             // interpolation: Kaiser-windowed sinc, 32 samples each side (stricter than a BS.1770 meter)
constexpr int kHalf = kTaps / 2;

// the interpolation filters: for each phase p (1..7), the weights of x[m - (kHalf - 1) .. m + kHalf] for the point m + p/8
struct Interp
{
    float w[kPhases][kTaps] {};
    static double i0 (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
    Interp()
    {
        const double beta = 8.0;
        for (int p = 1; p < kPhases; ++p)
        {
            const double fr = (double) p / kPhases; double sum = 0;
            for (int k = 0; k < kTaps; ++k)
            {
                const double t = (k - (kHalf - 1)) - fr, a = t / (kHalf + 1);    // distance from the point
                const double win = std::abs (a) < 1 ? i0 (beta * std::sqrt (1 - a * a)) / i0 (beta) : 0.0;
                w[p][k] = (float) (std::sin (kPi * t) / (kPi * t) * win); sum += w[p][k];
            }
            for (int k = 0; k < kTaps; ++k) w[p][k] = (float) (w[p][k] / sum);    // (flat at DC)
        }
    }
};
inline const Interp& interp() { static const Interp i; return i; }

struct Report                                   // for the window (written by the audio thread)
{
    std::atomic<int> fixes { 0 };               // since the last reset
    std::atomic<float> deepestDb { 0 };         // the deepest dip (dB, positive)
    std::atomic<float> inTp { -120 }, outTp { -120 };   // true peaks (dBTP), held and falling
    std::atomic<float> lastDb { 0 };            // the newest fix's depth (dB)
    std::atomic<long long> fixClock { 0 };      // counts fixes for the window's timeline
};

// one pass: look-ahead H + W, dips of half-length W
class Pass
{
public:
    void prepare (int halfLen)
    {
        W = std::max (2, halfLen); H = kHalf; L = H + W + 1;
        int n = 1; while (n < L + W + kTaps + 8) n <<= 1; mask = n - 1;
        for (auto& b : x) b.assign ((size_t) n, 0.0f);
        for (auto& b : gs) b.assign ((size_t) n, 1.0f);
        win.resize ((size_t) W + 1);
        for (int j = 0; j <= W; ++j) win[(size_t) j] = (float) (0.5 + 0.5 * std::cos (kPi * j / (W + 1)));   // raised cosine, 1 at the centre
        reset();
    }
    void reset() { for (auto& b : x) std::fill (b.begin(), b.end(), 0.0f); for (auto& b : gs) std::fill (b.begin(), b.end(), 1.0f); n = 0; lastOver = -1000000; }
    int latency() const { return L; }
    // one stereo sample in, one out (latency() later). ceiling: linear; link: both sides the same dip
    // returns the depth (linear gain) of a new fix started now, or 1 if none
    inline float tick (float& l, float& r, float ceilingIn, bool link, int nc) noexcept
    {
        const float ceiling = ceilingIn * 0.9886f;          // 0.1 dB under CEILING: other true-peak meters read peaks near Nyquist a little higher
        const long long now = n++;
        x[0][(size_t) (now & mask)] = l; x[1][(size_t) (now & mask)] = nc > 1 ? r : l;
        float fixDepth = 1.0f;
        // the interval between samples m and m + 1 (m = now - H): its highest point, from the sample and 7 points between
        const long long m = now - H;
        if (m >= kHalf)
        {
            float pk[2] = { 0, 0 };
            for (int c = 0; c < (nc > 1 ? 2 : 1); ++c)
            {
                const auto& b = x[(size_t) c];
                float p = std::abs (b[(size_t) (m & mask)]);
                if (std::max (p, std::abs (b[(size_t) ((m + 1) & mask)])) > ceiling * 0.3f)   // (music far under the ceiling can't be over it between the samples)
                    for (int ph = 1; ph < kPhases; ++ph)
                    {
                        const float* w = interp().w[ph]; float v = 0;
                        for (int k = 0; k < kTaps; ++k) v += w[k] * b[(size_t) ((m - (kHalf - 1) + k) & mask)];
                        p = std::max (p, std::abs (v));
                    }
                pk[c] = p;
            }
            if (nc < 2) pk[1] = pk[0];
            bool over = false;
            for (int c = 0; c < 2; ++c)
            {
                const float p = link ? std::max (pk[0], pk[1]) : pk[c];
                if (p <= ceiling) { if (link) break; continue; }
                over = true;
                const float r = ceiling / p * 0.9995f;
                // flat over m and m + 1, raised-cosine tails W either side
                for (int j = -W; j <= W + 1; ++j)
                {
                    const int d = j <= 0 ? -j : j - 1;
                    const float gg = 1.0f - (1.0f - r) * win[(size_t) std::min (d, W)];
                    for (int s = 0; s < 2; ++s)
                        if (link || s == c) { auto& slot = gs[(size_t) s][(size_t) ((m + j) & mask)]; slot = std::min (slot, gg); }
                }
                if (m > lastOver + 1) fixDepth = std::min (fixDepth, r);            // a new place (not the same peak's next interval)
                if (link) break;
            }
            if (over) lastOver = m;
        }
        // out: the sample L back, with every dip that reaches it applied
        const long long o = now - L;
        if (o < 0) { l = 0; r = 0; return fixDepth; }
        const float g0 = gs[0][(size_t) (o & mask)], g1 = gs[1][(size_t) (o & mask)];
        gs[0][(size_t) (o & mask)] = 1.0f; gs[1][(size_t) (o & mask)] = 1.0f;          // (the slot comes round again for a future sample)
        l = g0 == 1.0f ? x[0][(size_t) (o & mask)] : x[0][(size_t) (o & mask)] * g0;      // (untouched: the very same sample)
        r = g1 == 1.0f ? x[1][(size_t) (o & mask)] : x[1][(size_t) (o & mask)] * g1;
        return fixDepth;
    }
private:
    int W = 12, H = kHalf, L = 45; long long mask = 63, n = 0, lastOver = -1000000;
    std::array<std::vector<float>, 2> x, gs;
    std::vector<float> win;
};

struct Settings { double ceilingDb = -0.2, lengthMs = 0.5; bool link = true, delta = false; };   // delta: hear only what is taken away

class Engine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate; built = -1; apply (Settings {});
        tpIn.prepare(); tpOut.prepare();
        for (auto& d : dry) d.assign (8192, 0.0f); dp = 0;
    }
    // LENGTH changes the latency: the processor reports it
    int latencyFor (const Settings& s) const { return kPasses * (kHalf + halfFor (s.lengthMs) + 1); }
    void apply (const Settings& s)
    {
        set = s;
        const int h = halfFor (s.lengthMs);
        if (h != built) { built = h; for (auto& p : pass) p.prepare (h); }
    }
    void reset() { for (auto& p : pass) p.reset(); tpIn.reset(); tpOut.reset(); for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f); }
    void process (float* l, float* r, int n, int nc) noexcept
    {
        const float ceil = (float) std::pow (10.0, set.ceilingDb / 20.0);
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], b = r != nullptr ? r[i] : l[i];
            tpIn.push (a, b);
            const float d1 = pass[0].tick (a, b, ceil, set.link, nc);
            for (int k = 1; k < kPasses; ++k) pass[k].tick (a, b, ceil, set.link, nc);
            if (d1 < 1.0f)
            {
                report.fixes.fetch_add (1, std::memory_order_relaxed); report.fixClock.fetch_add (1, std::memory_order_relaxed);
                const float db = -20.0f * std::log10 (d1);
                report.lastDb.store (db); if (db > report.deepestDb.load()) report.deepestDb.store (db);
            }
            tpOut.push (a, b);
            {   // the input, as late as the output (for DELTA)
                const int lat = latencyFor (set), N = (int) dry[0].size();
                dry[0][(size_t) dp] = l[i]; dry[1][(size_t) dp] = r != nullptr ? r[i] : l[i];
                const int rp = (dp - lat + N) % N; dp = (dp + 1) % N;
                if (set.delta) { a = dry[0][(size_t) rp] - a; b = dry[1][(size_t) rp] - b; }
            }
            l[i] = a; if (r != nullptr) r[i] = b;
        }
        { const float v = tpIn.take(); if (v > report.inTp.load()) report.inTp.store (v); }        // (held until the window reads it)
        { const float v = tpOut.take(); if (v > report.outTp.load()) report.outTp.store (v); }
    }
    Report report;
private:
    int halfFor (double ms) const { return std::max (2, (int) std::lround (0.5 * std::clamp (ms, 0.25, 2.0) * 0.001 * sr)); }
    // a true-peak meter for the window: 4 points per sample, the block's highest (dBTP)
    struct Tp
    {
        float h[2][kTaps] {}; int p = 0; float pk = 0;
        void prepare() { reset(); }
        void reset() { for (auto& c : h) std::fill (std::begin (c), std::end (c), 0.0f); p = 0; pk = 0; }
        void push (float a, float b)
        {
            h[0][p] = a; h[1][p] = b; p = (p + 1) % kTaps;
            for (int c = 0; c < 2; ++c)
            {
                pk = std::max (pk, std::abs (c ? b : a));
                for (int ph = 2; ph < kPhases; ph += 2)
                {
                    const float* w = interp().w[ph]; float v = 0;
                    for (int k = 0; k < kTaps; ++k) v += w[k] * h[c][(p + k) % kTaps];
                    pk = std::max (pk, std::abs (v));
                }
            }
        }
        float take() { const float d = 20.0f * std::log10 (std::max (pk, 1.0e-6f)); pk = 0; return d; }
    };
    double sr = 48000; int built = -1; Settings set;
    static constexpr int kPasses = 3;      // (a dip itself bends the waveform a little: the later passes catch what is left)
    Pass pass[kPasses];
    std::array<std::vector<float>, 2> dry; int dp = 0;
    Tp tpIn, tpOut;
};
}
