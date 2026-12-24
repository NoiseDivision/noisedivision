#pragma once
// Band splits in linear phase. Up to three low-pass FIRs, each with the curve of a 4th-order Linkwitz-Riley low-pass
// (|LP| = 1 / (1 + (f/fc)^4)); the bands are their differences: LP1, LP2 - LP1, LP3 - LP2, and the input (delayed as much)
// minus the last. So the bands always add back up to the input exactly, and nothing in the split turns the phase (a
// minimum-phase split does, and on a bus or the master that raises the peaks a limiter then takes off for nothing).
// Three bands at f1 < f2 are low = LP1, mid = LP2 - LP1, high = input - LP2: the same as an LR4 split, in linear phase.
// The FIRs run as a uniformly partitioned FFT convolution: latency = one partition + half the filter (about 53 ms).
// Kernels: the filters' spectra, shared by the channels. Designed in prepare(), or again for new crossovers from the
// message thread (redesign()) into the slot the audio thread isn't using; the audio thread never allocates.
// Plain C++.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <mutex>
#include <vector>

namespace lps
{
// radix-2 complex FFT, in place
class Fft
{
public:
    void prepare (int size)
    {
        n = size; tw.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * 3.14159265358979323846 * i / n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void forward (std::complex<double>* x) const noexcept { run (x, false); }
    void inverse (std::complex<double>* x) const noexcept { run (x, true); const double s = 1.0 / n; for (int i = 0; i < n; ++i) x[i] *= s; }
private:
    void run (std::complex<double>* x, bool inv) const noexcept
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    const std::complex<double> w = inv ? std::conj (tw[(size_t) (j * step)]) : tw[(size_t) (j * step)];
                    const std::complex<double> u = x[i + j], v = x[i + j + len / 2] * w;
                    x[i + j] = u + v; x[i + j + len / 2] = u - v;
                }
        }
    }
    int n = 0; std::vector<std::complex<double>> tw; std::vector<int> rev;
};

static constexpr int P = 512;              // partition (FFT of 2P)
static constexpr int kMaxCuts = 3;

// the low-passes' partition spectra, in two slots
class Kernels
{
public:
    struct Slot { double f[kMaxCuts] {}; std::vector<std::complex<float>> H[kMaxCuts]; };
    // cuts: how many low-passes (1..3), f: their frequencies. butterHp: input - LP is then a 4th-order Butterworth high-pass
    // (-3 dB at f) instead of the Linkwitz-Riley curve (-6 dB at f)
    void prepare (double sampleRate, int cuts, const double* f, bool butterHp = false)
    {
        const std::lock_guard<std::mutex> hold (lock);                   // (not while the message thread is designing)
        sr = sampleRate; m = std::clamp (cuts, 1, kMaxCuts); butter = butterHp;
        half = std::max (64, (int) std::lround (2048.0 * sr / 48000.0));
        K = (2 * half + 1 + P - 1) / P;
        fft.prepare (2 * P);
        for (auto& s : slot) for (int c = 0; c < kMaxCuts; ++c) { s.H[c].assign (c < m ? (size_t) K * (P + 1) : 0, {}); s.f[c] = 0; }
        design (slot[0], f);
        active.store (0); seen.store (0);
        for (int c = 0; c < kMaxCuts; ++c) want_[c].store (c < m ? f[c] : 0.0);
    }
    void prepare (double sampleRate, double f1, double f2) { const double f[] = { f1, f2, 0.0 }; prepare (sampleRate, 2, f); }
    int latency() const noexcept { return P + half; }
    int partitions() const noexcept { return K; }
    int cuts() const noexcept { return m; }
    // audio thread: the crossovers it should have (cheap); true when a redesign is needed
    bool want (const double* f) noexcept
    {
        const auto& s = slot[active.load (std::memory_order_acquire)];
        bool same = true;
        for (int c = 0; c < m; ++c) same = same && std::abs (s.f[c] - f[c]) < 0.01;
        if (same) return false;
        for (int c = 0; c < m; ++c) want_[c].store (f[c]);
        return true;
    }
    bool want (double f1, double f2) noexcept { const double f[] = { f1, f2, 0.0 }; return want (f); }
    // message thread: designs the wanted crossovers into the free slot, once the audio thread has moved off it.
    // false: try again later
    bool redesign()
    {
        const std::unique_lock<std::mutex> hold (lock, std::try_to_lock);
        if (! hold.owns_lock()) return false;                               // (being prepared: try again later)
        if (K <= 0 || slot[0].H[0].empty()) return false;
        const int a = active.load (std::memory_order_acquire);
        if (seen.load (std::memory_order_acquire) != a) return false;          // the audio thread may still be reading the other slot
        double f[kMaxCuts] {}; bool same = true;
        for (int c = 0; c < m; ++c) { f[c] = want_[c].load(); same = same && std::abs (slot[a].f[c] - f[c]) < 0.01; }
        if (same) return true;
        design (slot[1 - a], f);
        active.store (1 - a, std::memory_order_release);
        return true;
    }
    // audio thread, once a block
    const Slot& use() noexcept { const int a = active.load (std::memory_order_acquire); seen.store (a, std::memory_order_release); return slot[a]; }
private:
    void design (Slot& s, const double* f)
    {
        const int L = 2 * half + 1;
        int M = 1; while (M < 8 * L) M <<= 1;
        Fft big; big.prepare (M);
        std::vector<std::complex<double>> lo ((size_t) M), buf ((size_t) 2 * P);
        std::vector<double> h ((size_t) K * P, 0.0);
        for (int c = 0; c < m; ++c)
        {
            for (int k = 0; k < M; ++k)
            {
                const double fr = (k <= M / 2 ? k : M - k) * sr / M;
                const double x4 = std::pow (fr / std::max (1.0, f[c]), 4.0);
                lo[(size_t) k] = butter ? 1.0 - x4 / std::sqrt (1.0 + x4 * x4) : 1.0 / (1.0 + x4);
            }
            big.inverse (lo.data());
            std::fill (h.begin(), h.end(), 0.0);
            for (int t = -half; t <= half; ++t)
            {
                const double pi = 3.14159265358979323846;
                const double w = 0.42 + 0.5 * std::cos (pi * t / (half + 1)) + 0.08 * std::cos (2 * pi * t / (half + 1));    // Blackman
                h[(size_t) (t + half)] = lo[(size_t) ((t + M) % M)].real() * w;
            }
            for (int k = 0; k < K; ++k)
            {
                std::fill (buf.begin(), buf.end(), std::complex<double> {});
                for (int i = 0; i < P; ++i) buf[(size_t) i] = h[(size_t) (k * P + i)];
                fft.forward (buf.data());
                auto* dst = s.H[c].data() + (ptrdiff_t) k * (P + 1);
                for (int i = 0; i <= P; ++i) dst[i] = std::complex<float> ((float) buf[(size_t) i].real(), (float) buf[(size_t) i].imag());
            }
            s.f[c] = f[c];
        }
    }
    double sr = 48000; int half = 2048, K = 9, m = 2; bool butter = false;
    Fft fft;
    Slot slot[2];
    std::atomic<int> active { 0 }, seen { 0 };
    std::atomic<double> want_[kMaxCuts];
    std::mutex lock;                    // prepare() and redesign(): never the audio thread
};

// one channel's split
class SplitN
{
public:
    void prepare (Kernels& k)
    {
        kern = &k; K = k.partitions(); m = k.cuts();
        fft.prepare (2 * P);
        X.assign ((size_t) K * (P + 1), {}); frame.assign ((size_t) 2 * P, 0.0);
        for (int c = 0; c < kMaxCuts; ++c) { acc[c].assign ((size_t) P + 1, {}); out[c].assign ((size_t) P, 0.0f); }
        work.assign ((size_t) 2 * P, {});
        dly.assign ((size_t) k.latency(), 0.0f);
        reset();
    }
    int latency() const noexcept { return (int) dly.size(); }
    int bands() const noexcept { return m + 1; }
    void reset() noexcept
    {
        std::fill (X.begin(), X.end(), std::complex<float> {}); std::fill (frame.begin(), frame.end(), 0.0);
        for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
        std::fill (dly.begin(), dly.end(), 0.0f);
        pos = 0; xi = 0; dp = 0;
    }
    // one sample in; b[0 .. use] out (latency() samples late), using the first `use` cuts (1..cuts()); they add up to the input, delayed
    inline void tick (float in, float* b, int use) noexcept
    {
        use = std::clamp (use, 1, m);
        const float late = dly[(size_t) dp]; dly[(size_t) dp] = in; if (++dp == (int) dly.size()) dp = 0;
        float prev = 0;
        for (int c = 0; c < use; ++c) { const float lp = out[c][(size_t) pos]; b[c] = lp - prev; prev = lp; }
        b[use] = late - prev;
        frame[(size_t) (P + pos)] = in;
        if (++pos == P) { block(); pos = 0; }
    }
    // the input, delayed as much as the bands (for when no split is wanted but the timing must stay)
    inline float lastLate() const noexcept { return dly[(size_t) dp]; }
private:
    void block() noexcept
    {
        const auto& s = kern->use();
        // the newest partition's spectrum (overlap-save: the last 2P samples); only bins 0..P are kept (the signal is real)
        xi = (xi + K - 1) % K;
        for (int i = 0; i < 2 * P; ++i) work[(size_t) i] = frame[(size_t) i];
        fft.forward (work.data());
        auto* xs = X.data() + (ptrdiff_t) xi * (P + 1);
        for (int i = 0; i <= P; ++i) xs[i] = std::complex<float> ((float) work[(size_t) i].real(), (float) work[(size_t) i].imag());
        for (int c = 0; c < m; ++c) std::fill (acc[c].begin(), acc[c].end(), std::complex<float> {});
        for (int k = 0; k < K; ++k)
        {
            const auto* x = X.data() + (ptrdiff_t) ((xi + k) % K) * (P + 1);
            for (int c = 0; c < m; ++c)
            {
                const auto* h = s.H[c].data() + (ptrdiff_t) k * (P + 1); auto* a = acc[c].data();
                for (int i = 0; i <= P; ++i) a[i] += x[i] * h[i];
            }
        }
        // back two at a time in one inverse: a + i * b (each is real, so their spectra mirror)
        const std::complex<double> j (0.0, 1.0);
        for (int c = 0; c < m; c += 2)
        {
            const bool two = c + 1 < m;
            for (int i = 0; i <= P; ++i)
            {
                const std::complex<double> A (acc[c][(size_t) i]), B (two ? std::complex<double> (acc[c + 1][(size_t) i]) : std::complex<double> {});
                work[(size_t) i] = A + j * B;
                if (i > 0 && i < P) work[(size_t) (2 * P - i)] = std::conj (A) + j * std::conj (B);
            }
            fft.inverse (work.data());
            for (int i = 0; i < P; ++i) { out[c][(size_t) i] = (float) work[(size_t) (P + i)].real(); if (two) out[c + 1][(size_t) i] = (float) work[(size_t) (P + i)].imag(); }
        }
        std::copy (frame.begin() + P, frame.end(), frame.begin());       // this block becomes the older half
    }
    Kernels* kern = nullptr; int K = 9, m = 2, pos = 0, xi = 0, dp = 0;
    Fft fft;
    std::vector<std::complex<float>> X, acc[kMaxCuts];
    std::vector<std::complex<double>> work;
    std::vector<double> frame;
    std::vector<float> out[kMaxCuts], dly;
};

// three bands at two crossovers
class Split3
{
public:
    void prepare (Kernels& k) { s.prepare (k); }
    int latency() const noexcept { return s.latency(); }
    void reset() noexcept { s.reset(); }
    inline void tick (float in, float& low, float& mid, float& high) noexcept { float b[3]; s.tick (in, b, 2); low = b[0]; mid = b[1]; high = b[2]; }
private:
    SplitN s;
};
}
