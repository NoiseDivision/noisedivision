#pragma once
// VITALS: the meters that must not miss a sample. They run on the audio thread.
//   - Loudness to ITU-R BS.1770-5 / EBU R128: momentary (400 ms), short-term (3 s), integrated (gated), LRA (EBU Tech 3342)
//   - True peak: 4x oversampled (2x at 88.2/96 kHz, as is above), sample peak, clipped samples
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace vt
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

// the K-weighting of BS.1770 for any sample rate: the head shelf (+4 dB above ~1.7 kHz) and the RLB high-pass (~38 Hz).
// Derived from the analog prototypes, so it matches the standard's 48 kHz coefficients exactly.
inline void kWeighting (double fs, Biquad& shelf, Biquad& hp)
{
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2.0 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2.0 * (K * K - 1.0) / a0; shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
        hp.a1 = 2.0 * (K * K - 1.0) / a0; hp.a2 = (1.0 - K / Q + K * K) / a0;
    }
}

// a histogram of loudness values (0.01 LU steps from -70 to +5 LUFS) for gating without keeping every block
struct LoudnessHistogram
{
    static constexpr double lo = -70.0, step = 0.01;
    static constexpr int n = 7501;
    std::vector<unsigned> count = std::vector<unsigned> (n, 0u);
    unsigned total = 0;
    void clear() { std::fill (count.begin(), count.end(), 0u); total = 0; }
    void add (double lufs) { if (lufs < lo) return; const int i = std::min (n - 1, (int) std::lround ((lufs - lo) / step)); ++count[(size_t) i]; ++total; }
    static double powOf (int i) { return std::pow (10.0, (lo + i * step + 0.691) / 10.0); }
    // integrated loudness: blocks above -70, then above (their mean - 10 LU)
    double integrated() const
    {
        if (total == 0) return -120.0;
        double s = 0; unsigned c = 0;
        for (int i = 0; i < n; ++i) if (count[(size_t) i]) { s += powOf (i) * count[(size_t) i]; c += count[(size_t) i]; }
        const double rel = -0.691 + 10.0 * std::log10 (s / c) - 10.0;
        const int i0 = std::max (0, (int) std::ceil ((rel - lo) / step));
        s = 0; c = 0;
        for (int i = i0; i < n; ++i) if (count[(size_t) i]) { s += powOf (i) * count[(size_t) i]; c += count[(size_t) i]; }
        return c ? -0.691 + 10.0 * std::log10 (s / c) : -120.0;
    }
    // loudness range: short-term values above -70 and above (their mean - 20 LU); 95th minus 10th percentile
    double range() const
    {
        if (total < 2) return 0.0;
        double s = 0; unsigned c = 0;
        for (int i = 0; i < n; ++i) if (count[(size_t) i]) { s += powOf (i) * count[(size_t) i]; c += count[(size_t) i]; }
        const double rel = -0.691 + 10.0 * std::log10 (s / c) - 20.0;
        const int i0 = std::max (0, (int) std::ceil ((rel - lo) / step));
        unsigned m = 0; for (int i = i0; i < n; ++i) m += count[(size_t) i];
        if (m < 2) return 0.0;
        auto pct = [&] (double p)
        {
            const double target = p * (m - 1); unsigned acc = 0;
            for (int i = i0; i < n; ++i) { acc += count[(size_t) i]; if (acc > target) return lo + i * step; }
            return lo + (n - 1) * step;
        };
        return pct (0.95) - pct (0.10);
    }
};

// true peak: polyphase interpolation, 4 phases x 16 taps (Kaiser-windowed sinc, about -80 dB stopband)
struct TruePeak
{
    int os = 4; static constexpr int taps = 48;   // flat to 0.004 dB up to 0.45 fs
    std::vector<std::array<float, taps>> ph;
    std::array<std::array<float, taps>, 2> hist {}; int pos = 0;
    void prepare (double fs)
    {
        os = fs < 96000.0 - 1 ? 4 : fs < 192000.0 - 1 ? 2 : 1;
        ph.assign ((size_t) os, {});
        const double beta = 7.0;
        auto bessel0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        const int N = taps * os; const double c = N / 2.0;   // phases at 0, 1/4, 1/2, 3/4 of a sample
        for (int p = 0; p < os; ++p)
            for (int k = 0; k < taps; ++k)
            {
                const int i = k * os + p; const double x = (i - c) / os;
                const double w = bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - std::pow ((i - c) / c, 2.0)))) / bessel0 (beta);
                ph[(size_t) p][(size_t) k] = (float) ((std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * w);
            }
        for (auto& h : hist) h.fill (0.0f); pos = 0;
    }
    // returns the largest |value| between the last sample and this one, on both channels
    inline float push (float l, float r)
    {
        hist[0][(size_t) pos] = l; hist[1][(size_t) pos] = r; pos = (pos + 1) % taps;
        float m = 0;
        for (int c = 0; c < 2; ++c)
            for (int p = 0; p < os; ++p)
            {
                float s = 0; const auto& h = ph[(size_t) p]; const auto& x = hist[(size_t) c];
                for (int k = 0; k < taps; ++k) s += h[(size_t) k] * x[(size_t) ((pos + k) % taps)];
                m = std::max (m, std::abs (s));
            }
        return m;
    }
};

// everything the audio thread measures; the editor reads the atomics
struct Meters
{
    // published
    std::atomic<float> momentary { -120 }, shortTerm { -120 }, integrated { -120 }, lra { 0 }, maxMomentary { -120 }, maxShort { -120 };
    std::atomic<float> truePeak { -120 }, truePeakL { -120 }, truePeakR { -120 }, samplePeak { -120 }, tpNowL { -120 }, tpNowR { -120 };
    std::atomic<int> clips { 0 }, overs { 0 };            // samples at or over 0 dBFS; true peaks over the ceiling (-1 dBTP default)
    std::atomic<float> ceiling { -1.0f };
    std::atomic<float> tpSinceRead { 0 };                 // the highest true peak (linear) since the engine last took it
    std::atomic<bool> resetRequest { false };
    std::atomic<double> seconds { 0 };                    // how long the integrated reading has been measuring

    void prepare (double sampleRate)
    {
        fs = sampleRate; blockLen = std::max (1, (int) std::lround (fs * 0.1));
        for (int c = 0; c < 2; ++c) kWeighting (fs, shelf[c], hp[c]);
        tp.prepare (fs);
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { shelf[c].reset(); hp[c].reset(); }
        blocks.fill (0.0); nBlocks = 0; bpos = 0; acc = 0; accN = 0;
        histI.clear(); histS.clear(); tpMax = tpL = tpR = spMax = 0; nClips = nOvers = 0; samples = 0;
        momentary = -120; shortTerm = -120; integrated = -120; lra = 0; maxMomentary = -120; maxShort = -120;
        truePeak = -120; truePeakL = -120; truePeakR = -120; samplePeak = -120; clips = 0; overs = 0; seconds = 0;
        holdL = holdR = 0;
    }
    void process (const float* l, const float* r, int n)
    {
        if (resetRequest.exchange (false)) reset();
        const float ceil = std::pow (10.0f, ceiling.load() / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i], xr = r ? r[i] : l[i];
            const double kl = hp[0].run (shelf[0].run (xl)), kr = hp[1].run (shelf[1].run (xr));
            acc += kl * kl + (r ? kr * kr : 0.0);
            // peaks
            const float al = std::abs (xl), ar = std::abs (xr);
            spMax = std::max (spMax, std::max (al, ar));
            if (al >= 1.0f || ar >= 1.0f) ++nClips;
            tp.hist[0][(size_t) tp.pos] = xl; tp.hist[1][(size_t) tp.pos] = xr; tp.pos = (tp.pos + 1) % TruePeak::taps;
            float pl = 0, pr = 0;
            for (int p = 0; p < tp.os; ++p)
            {
                float sl = 0, sr = 0; const auto& h = tp.ph[(size_t) p];
                for (int k = 0; k < TruePeak::taps; ++k) { const int j = (tp.pos + k) % TruePeak::taps; sl += h[(size_t) k] * tp.hist[0][(size_t) j]; sr += h[(size_t) k] * tp.hist[1][(size_t) j]; }
                pl = std::max (pl, std::abs (sl)); pr = std::max (pr, std::abs (sr));
            }
            if (std::max (pl, pr) > ceil) { if (! overNow) { ++nOvers; overNow = true; } } else overNow = false;
            tpL = std::max (tpL, pl); tpR = std::max (tpR, pr); tpMax = std::max (tpMax, std::max (pl, pr)); tpBlk = std::max (tpBlk, std::max (pl, pr));
            holdL = std::max (holdL * holdFall, pl); holdR = std::max (holdR * holdFall, pr);
            if (++accN >= blockLen) endBlock();
        }
        samples += n;
        { float o = tpSinceRead.load(); while (tpBlk > o && ! tpSinceRead.compare_exchange_weak (o, tpBlk)) {} tpBlk = 0; }
        auto db = [] (double v) { return v > 1e-12 ? (float) (20.0 * std::log10 (v)) : -120.0f; };
        truePeak = db (tpMax); truePeakL = db (tpL); truePeakR = db (tpR); samplePeak = db (spMax);
        tpNowL = db (holdL); tpNowR = db (holdR);
        clips = nClips; overs = nOvers; seconds = samples / fs;
    }

private:
    void endBlock()
    {
        blocks[(size_t) bpos] = acc / accN; bpos = (bpos + 1) % 30; nBlocks = std::min (nBlocks + 1, 30);
        acc = 0; accN = 0;
        auto lufsOf = [&] (int k)
        {
            double s = 0; for (int j = 0; j < k; ++j) s += blocks[(size_t) ((bpos - 1 - j + 30) % 30)];
            return -0.691 + 10.0 * std::log10 (s / k + 1e-30);
        };
        if (nBlocks >= 4)
        {
            const double m = lufsOf (4);
            momentary = (float) m; maxMomentary = std::max (maxMomentary.load(), (float) m);
            histI.add (m);                       // 400 ms gating blocks, 75% overlap
            integrated = (float) histI.integrated();
        }
        if (nBlocks >= 30)
        {
            const double s = lufsOf (30);
            shortTerm = (float) s; maxShort = std::max (maxShort.load(), (float) s);
            histS.add (s);                       // short-term values at 10 Hz, for LRA
            lra = (float) histS.range();
        }
        else if (nBlocks >= 1) shortTerm = (float) lufsOf (nBlocks);
    }
    double fs = 48000; int blockLen = 4800;
    Biquad shelf[2], hp[2]; TruePeak tp;
    std::array<double, 30> blocks {}; int nBlocks = 0, bpos = 0; double acc = 0; int accN = 0;
    LoudnessHistogram histI, histS;
    float tpMax = 0, tpL = 0, tpR = 0, spMax = 0, holdL = 0, holdR = 0, tpBlk = 0; const float holdFall = 0.99995f;
    int nClips = 0, nOvers = 0; bool overNow = false; double samples = 0;
};
}
