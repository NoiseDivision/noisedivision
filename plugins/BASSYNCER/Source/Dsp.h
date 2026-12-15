#pragma once
// BASSYNCER: the DSP building blocks
#include <cmath>
#include <array>
#include <vector>
#include <complex>
#include <atomic>
#include <algorithm>

namespace bs
{
constexpr double kPi = 3.14159265358979323846;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (1.0e-12, g)); }
inline double midiToHz (double n)  { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }
inline double hzToMidi (double f)  { return 69.0 + 12.0 * std::log2 (std::max (1.0e-6, f) / 440.0); }
inline double wrapPi (double a)    { while (a > kPi) a -= 2 * kPi; while (a <= -kPi) a += 2 * kPi; return a; }

// one-pole smoother: time constant in seconds
struct OnePole
{
    double a = 0, y = 0;
    void setTime (double seconds, double fs) { a = seconds <= 0 ? 1.0 : 1.0 - std::exp (-1.0 / (seconds * fs)); }
    double run (double x) { y += a * (x - y); return y; }
};

// envelope with separate attack and release (on |x| or on a level)
struct Env
{
    double att = 1, rel = 1, y = 0;
    void set (double attS, double relS, double fs)
    {
        att = attS <= 0 ? 1.0 : 1.0 - std::exp (-1.0 / (attS * fs));
        rel = relS <= 0 ? 1.0 : 1.0 - std::exp (-1.0 / (relS * fs));
    }
    double run (double x) { y += (x > y ? att : rel) * (x - y); return y; }
};

// the Cytomic state-variable filter (stable while its frequency moves): low, band, high, notch, allpass
struct Svf
{
    double g = 0, k = 1.41421356, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    double low = 0, band = 0, high = 0;
    void set (double fc, double q, double fs)
    {
        fc = std::clamp (fc, 5.0, 0.49 * fs);
        g = std::tan (kPi * fc / fs); k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }
    void run (double x)
    {
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        low = v2; band = v1; high = x - k * v1 - v2;
    }
    double lp (double x) { run (x); return low; }
    double hp (double x) { run (x); return high; }
    double bp (double x) { run (x); return band; }
    double notch (double x) { run (x); return low + high; }
    double ap (double x) { run (x); return x - 2.0 * k * band; }
};

// Linkwitz-Riley 24 dB/oct: low and high outputs are in phase at every frequency and sum to a 2nd-order allpass
struct LR4
{
    Svf a, b; double fc = 100, fs = 48000;
    void set (double f, double rate) { fc = f; fs = rate; a.set (f, 0.70710678, rate); b.set (f, 0.70710678, rate); }
    void reset() { a.reset(); b.reset(); }
    double lp (double x) { return b.lp (a.lp (x)); }
    double hp (double x) { return b.hp (a.hp (x)); }
};

// the allpass an LR4 pair sums to (so a band that skips the split keeps the same phase)
struct LR4Ap
{
    Svf s;
    void set (double f, double fs) { s.set (f, 0.70710678, fs); }
    void reset() { s.reset(); }
    double run (double x) { return s.ap (x); }
};

// a wideband 90-degree phase splitter: two chains of first-order allpasses whose phases differ by 90 degrees
// (within 1.7 degrees from 12 Hz to 22 kHz, before the bilinear warp at the top). Designed numerically for BASSYNCER.
// out: a (in phase) and b (90 degrees behind a). Any rotation by theta: a cos(theta) - b sin(theta).
struct Hilbert
{
    static constexpr int N = 10;
    std::array<double, N> ca {}, cb {}, xa {}, ya {}, xb {}, yb {};
    void prepare (double fs)
    {
        static const double pa[N] = { 3.87821, 11.5041, 29.5398, 136.039, 364.947, 997.225, 4680.65, 10726.8, 69409.8, 111009 };
        static const double pb[N] = { 3.33001, 5.26912, 16.1276, 62.6569, 249.124, 551.363, 2059.4, 9338.39, 13687.6, 360438 };
        const double c = 2.0 * fs;
        for (int i = 0; i < N; ++i)
        {
            const double p1 = 2 * kPi * pa[i], p2 = 2 * kPi * pb[i];
            ca[(size_t) i] = (p1 - c) / (p1 + c); cb[(size_t) i] = (p2 - c) / (p2 + c);
        }
        reset();
    }
    void reset() { xa.fill (0); ya.fill (0); xb.fill (0); yb.fill (0); }
    void run (double x, double& a, double& b)
    {
        double u = x;
        for (int i = 0; i < N; ++i) { const double y = ca[(size_t) i] * u + xa[(size_t) i] - ca[(size_t) i] * ya[(size_t) i]; xa[(size_t) i] = u; ya[(size_t) i] = y; u = y; }
        a = u; u = x;
        for (int i = 0; i < N; ++i) { const double y = cb[(size_t) i] * u + xb[(size_t) i] - cb[(size_t) i] * yb[(size_t) i]; xb[(size_t) i] = u; yb[(size_t) i] = y; u = y; }
        b = u;
    }
};

// a delay line (for HQ's look-ahead)
struct Delay
{
    std::vector<float> buf; int w = 0, d = 0;
    void prepare (int maxLen) { buf.assign ((size_t) std::max (1, maxLen + 1), 0.0f); w = 0; }
    void setDelay (int n) { d = std::clamp (n, 0, (int) buf.size() - 1); }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
    float run (float x)
    {
        if (d == 0) return x;
        buf[(size_t) w] = x; int r = w - d; if (r < 0) r += (int) buf.size();
        w = (w + 1) % (int) buf.size(); return buf[(size_t) r];
    }
};

// pitch: YIN on a decimated, low-passed signal. Monophonic bass, 25-400 Hz. push() every sample; it re-estimates
// every 10 ms. hz = 0 while unvoiced.
struct PitchTracker
{
    double fs = 48000; int dec = 12; double dfs = 4000;
    Svf l1, l2; int cnt = 0, hopCnt = 0, hop = 40;
    std::vector<float> ring; int rw = 0; int win = 320, maxLag = 160, minLag = 10;
    std::vector<double> d, xs;
    double hz = 0, level = 0, aperiodicity = 1; Env lev;
    std::array<double, 3> recent {}; int ri = 0;
    void prepare (double rate)
    {
        fs = rate; dec = std::max (1, (int) std::lround (fs / 4000.0)); dfs = fs / dec;
        l1.set (700, 0.7071, fs); l2.set (700, 0.7071, fs);
        maxLag = (int) std::ceil (dfs / 25.0); minLag = std::max (2, (int) std::floor (dfs / 400.0));
        win = 2 * maxLag; hop = std::max (1, (int) (dfs * 0.010));
        ring.assign ((size_t) (win + maxLag + 8), 0.0f); rw = 0; d.assign ((size_t) maxLag + 2, 0.0); xs.assign ((size_t) (2 * maxLag + 2), 0.0);
        lev.set (0.005, 0.15, dfs); hz = 0; recent.fill (0);
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); hz = 0; l1.reset(); l2.reset(); recent.fill (0); }
    // returns true when a new estimate was made
    bool push (double x)
    {
        const double y = l2.lp (l1.lp (x));
        if (++cnt < dec) return false;
        cnt = 0;
        ring[(size_t) rw] = (float) y; rw = (rw + 1) % (int) ring.size();
        level = lev.run (std::abs (y));
        if (++hopCnt < hop) return false;
        hopCnt = 0; estimate(); return true;
    }
    void estimate()
    {
        const int n = (int) ring.size(), W = maxLag;            // compare W samples against the next ones
        auto at = [&] (int i) { int k = rw - (W + maxLag + 1) + i; while (k < 0) k += n; return (double) ring[(size_t) (k % n)]; };   // the newest 2 x maxLag samples
        if (level < 0.0008) { hz = 0; aperiodicity = 1; return; }
        d[0] = 0; double run = 0; int best = -1;
        auto& x = xs; for (int i = 0; i <= W + maxLag; ++i) x[(size_t) i] = at (i);   // (allocated in prepare: no allocation on the audio thread)
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double s = 0; for (int i = 0; i < W; ++i) { const double e = x[(size_t) i] - x[(size_t) (i + tau)]; s += e * e; }
            run += s; d[(size_t) tau] = run > 0 ? s * tau / run : 1.0;
        }
        for (int tau = minLag; tau < maxLag; ++tau)
            if (d[(size_t) tau] < 0.15) { while (tau + 1 < maxLag && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau; best = tau; break; }
        if (best < 0)
        {   // no dip under the threshold: the global minimum, if it is reasonably clear
            double m = 1e9; for (int tau = minLag; tau < maxLag; ++tau) if (d[(size_t) tau] < m) { m = d[(size_t) tau]; best = tau; }
            if (m > 0.35) { hz = 0; aperiodicity = m; return; }
        }
        aperiodicity = d[(size_t) best];
        double t = best;
        if (best > 1 && best < maxLag - 1)
        {
            const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1], den = a - 2 * b + c;
            if (std::abs (den) > 1e-12) t += 0.5 * (a - c) / den;
        }
        const double f = dfs / t;
        // a median of the last three steadies octave slips
        recent[(size_t) ri] = f; ri = (ri + 1) % 3;
        std::array<double, 3> r = recent; std::sort (r.begin(), r.end());
        hz = r[0] > 0 ? r[1] : f;
    }
};

// K-weighted short-term loudness (3 s), for gain matching and the readouts
struct Loudness
{
    struct Bq { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    std::array<Bq, 2> shelf, hp; std::vector<double> blocks; int blockLen = 4800, n = 0, bi = 0, filled = 0; double acc = 0, lufs = -120;
    void prepare (double fs)
    {
        for (int c = 0; c < 2; ++c)
        {
            {
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
                auto& s = shelf[(size_t) c];
                s.b0 = (Vh + Vb * K / Q + K * K) / a0; s.b1 = 2.0 * (K * K - Vh) / a0; s.b2 = (Vh - Vb * K / Q + K * K) / a0; s.a1 = 2.0 * (K * K - 1.0) / a0; s.a2 = (1.0 - K / Q + K * K) / a0;
            }
            {
                const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
                auto& h = hp[(size_t) c];
                h.b0 = 1.0 / a0; h.b1 = -2.0 / a0; h.b2 = 1.0 / a0; h.a1 = 2.0 * (K * K - 1.0) / a0; h.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        blockLen = std::max (1, (int) (fs * 0.1)); blocks.assign (30, 0.0); n = bi = filled = 0; acc = 0; lufs = -120;
    }
    void run (double l, double r)
    {
        const double a = hp[0].run (shelf[0].run (l)), b = hp[1].run (shelf[1].run (r));
        acc += a * a + b * b;
        if (++n >= blockLen)
        {
            blocks[(size_t) bi] = acc / n; bi = (bi + 1) % 30; filled = std::min (30, filled + 1); acc = 0; n = 0;
            double s = 0; for (int i = 0; i < filled; ++i) s += blocks[(size_t) i];
            s /= std::max (1, filled); lufs = s > 1e-12 ? -0.691 + 10.0 * std::log10 (s) : -120.0;
        }
    }
};

// a ring the audio thread writes and the editor reads (a picture of the recent signal; a torn read only shows)
template <int Size>
struct ScopeRing
{
    std::array<float, Size> d {}; std::atomic<int> w { 0 };
    void push (float x) { const int i = w.load (std::memory_order_relaxed); d[(size_t) i] = x; w.store ((i + 1) & (Size - 1), std::memory_order_release); }
    // copies the newest n samples, oldest first
    void latest (float* out, int n) const
    {
        const int e = w.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) out[i] = d[(size_t) ((e - n + i) & (Size - 1))];
    }
};
}

namespace bs
{
// GLUE: a gentle bus compressor (SNAPLINE's GLUE character: a soft knee, an AUTO release of a fast and a slow path).
// The threshold follows the material's own average level, so AMOUNT means "how much glue" at any level coming in.
// Styles: 0 SUBTLE (1.5:1, slow attack), 1 MEDIUM (2:1), 2 PUNCH (4:1, the attack lets the hits through).
// run() takes a level (dB) and the time it covers (samples): per sample, or per block (LINK). Returns the gain (dB).
struct Glue
{
    double fs = 48000, avg = -30, avgPw = 0, grFast = 0, grSlow = 0, makeup = 0, gr = 0, pw = 0; bool primed = false;
    void prepare (double rate) { fs = rate; avg = -30; avgPw = 0; grFast = grSlow = makeup = gr = 0; pw = 0; primed = false; }
    static double curve (double over, double ratio, double knee)
    {
        const double slope = 1.0 / ratio - 1.0;
        if (2 * over < -knee) return 0.0;
        if (2 * over > knee) return slope * over;
        const double k = over + knee * 0.5; return slope * k * k / (2 * knee);
    }
    double run (double levelDb, double samples, double amount, int style)
    {
        if (amount <= 0.001) { gr = grFast = grSlow = makeup = 0; return 0.0; }
        static const double ratio[] = { 1.5, 2.0, 4.0 }, knee[] = { 10, 8, 6 }, att[] = { 0.030, 0.015, 0.040 }, rel[] = { 0.180, 0.140, 0.100 };
        style = std::clamp (style, 0, 2);
        auto coef = [&] (double tau) { return 1.0 - std::exp (-samples / (tau * fs)); };
        // the level as an RMS over 40 ms: longer than a bass cycle, so the gain never follows the waveform itself
        pw += coef (0.040) * (std::pow (10.0, levelDb / 10.0) - pw); levelDb = 10.0 * std::log10 (pw + 1e-12);
        // (the material's own level: a 3 s average of its power - not of its dB, which on music with hits sits well under
        // the level you hear and would make every amount compress hard)
        if (levelDb > -70) { if (! primed) { avgPw = pw; primed = true; } avgPw += coef (3.0) * (pw - avgPw); avg = 10.0 * std::log10 (avgPw + 1e-12); }
        const double T = avg + 6.0 - 14.0 * amount;                           // (100 %: 8 dB under the average)
        const double target = curve (levelDb - T, ratio[style], knee[style]);
        grFast += (target < grFast ? coef (att[style]) : coef (rel[style])) * (target - grFast);
        grSlow += coef (1.0) * (grFast - grSlow);
        gr = 0.6 * grFast + 0.4 * grSlow;
        makeup += coef (2.0) * (-0.5 * gr - makeup);                         // (half the usual reduction back: the level holds)
        return gr + makeup;
    }
};

// A linear-phase band for FOCUS: the input's content between lo and hi Hz, exactly in phase with the input delayed by
// latency() samples, so  x(delayed) + (g - 1) * band  changes that band by exactly g and leaves everything else (and,
// at g = 1, the whole signal) untouched. Done at a low rate (about 1.5 kHz): decimate (linear-phase FIR), two windowed
// sinc lowpasses there (hi minus lo), interpolate back. Lowpass transitions about 50 Hz wide; the band may move.
class LinBand
{
public:
    void prepare (double rate)
    {
        fs = rate > 1000.0 ? rate : 48000.0; M = std::max (8, (int) std::lround (fs / 1500.0)); fsL = fs / M;
        const double pass = std::min (330.0, 0.22 * fsL), stop = std::max (pass + 0.1 * fsL, fsL - pass), dw = 2 * kPi * (stop - pass) / fs;
        Nd = std::clamp ((int) std::ceil (82.0 / (2.285 * dw)), 31, 8191) | 1;
        hd.assign ((size_t) Nd, 0.0); const double fcd = 0.5 * (pass + stop) / fs; double sum = 0;
        for (int i = 0; i < Nd; ++i) { const double t = i - (Nd - 1) * 0.5; hd[(size_t) i] = sinc (2 * fcd * t) * 2 * fcd * kaiser (i, Nd, 8.96); sum += hd[(size_t) i]; }
        for (auto& v : hd) v /= sum;
        wl.assign ((size_t) NL, 0.0); for (int i = 0; i < NL; ++i) wl[(size_t) i] = kaiser (i, NL, 6.0);
        hl.assign ((size_t) NL, 0.0); hlo.assign ((size_t) NL, 0.0);
        xs.assign ((size_t) (2 * Nd), 0.0); ds.assign ((size_t) (2 * NL), 0.0); ys.assign ((size_t) (2 * Nd / M + 4), 0.0);
        curHi = curLo = -1; reset();
    }
    void reset() { std::fill (xs.begin(), xs.end(), 0.0); std::fill (ds.begin(), ds.end(), 0.0); std::fill (ys.begin(), ys.end(), 0.0); xw = dw_ = yw = 0; ph = 0; }
    int latency() const { return (Nd - 1) + M * (NL - 1) / 2; }
    // edgeOct: 0 = the sharpest edges (~50 Hz, centred on the handles); > 0 = soft edges: the region keeps its full
    // processing up to each handle and fades over about edgeOct octaves beyond it (below the low one, above the high)
    static double softShift (double edgeOct) { return edgeOct > 0 ? std::pow (2.0, 0.32 * edgeOct) : 1.0; }
    void setBand (double lo, double hi, double edgeOct = 0.0)
    {
        const bool edgeMoved = std::abs (edgeOct - curEdge) > 1e-6; curEdge = edgeOct;
        if (edgeMoved || std::abs (hi - curHi) > 0.002 * hi) { designLP (hl, hi * softShift (edgeOct), fsL, edgeOct); curHi = hi; }
        const double l2 = lo > 21.0 ? lo : 0.0;
        if (edgeMoved || std::abs (l2 - curLo) > 0.002 * std::max (1.0, l2)) { if (l2 > 0) designLP (hlo, l2 / softShift (edgeOct), fsL, edgeOct); else std::fill (hlo.begin(), hlo.end(), 0.0); curLo = l2; }
    }
    double lowRate() const { return fsL; }
    static constexpr int kTaps = 121;
    // one of the band's lowpasses (linear phase, kTaps at the low rate fsL; 1.0 at DC): sharp (a Kaiser windowed sinc
    // over all the taps) or soft (a shorter window: its transition is edgeOct octaves wide around fc). The editor's
    // gain curve uses the same design, so what it draws is what the band does.
    static void designLP (std::vector<double>& h, double fc, double fsL, double edgeOct)
    {
        h.assign ((size_t) kTaps, 0.0);
        const double f = std::min (fc, 0.45 * fsL) / fsL;
        int n = kTaps;
        if (edgeOct > 0.0)
        {
            const double width = fc * (std::pow (2.0, edgeOct * 0.5) - std::pow (2.0, -edgeOct * 0.5));   // Hz
            n = std::clamp ((int) std::lround (1.0 + 1.9 * fsL / std::max (1.0, width)) | 1, 9, kTaps);   // (the audible 10..90 % part of the fade is about that wide)
        }
        const double beta = 6.0; double sum = 0; const int c = (kTaps - 1) / 2, h2 = (n - 1) / 2;
        for (int i = c - h2; i <= c + h2; ++i)
        {
            const double t = i - c;
            h[(size_t) i] = 2 * f * sinc (2 * f * t) * kaiser (i - (c - h2), n, beta); sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
    }
    // that lowpass's response at f Hz (real: it's linear phase, centred)
    static double responseLP (const std::vector<double>& h, double f, double fsL)
    {
        const int c = (kTaps - 1) / 2; double s = 0;
        for (int i = 0; i < kTaps; ++i) if (h[(size_t) i] != 0.0) s += h[(size_t) i] * std::cos (2 * kPi * f / fsL * (i - c));
        return s;
    }
    double run (double x)
    {
        // input history (doubled ring: a contiguous window always)
        xw = (xw + 1) % Nd; xs[(size_t) xw] = xs[(size_t) (xw + Nd)] = x;
        if (++ph >= M)
        {   // a low-rate sample: decimate, then the band (hi lowpass minus lo lowpass)
            ph = 0;
            double a = 0; const double* w = &xs[(size_t) (xw + 1)];          // (oldest .. newest)
            for (int i = 0; i < Nd; ++i) a += hd[(size_t) (Nd - 1 - i)] * w[i];
            dw_ = (dw_ + 1) % NL; ds[(size_t) dw_] = ds[(size_t) (dw_ + NL)] = a;
            double b = 0; const double* v = &ds[(size_t) (dw_ + 1)];
            for (int i = 0; i < NL; ++i) b += (hl[(size_t) (NL - 1 - i)] - hlo[(size_t) (NL - 1 - i)]) * v[i];
            const int Ny = (int) ys.size() / 2; yw = (yw + 1) % Ny; ys[(size_t) yw] = ys[(size_t) (yw + Ny)] = b;
        }
        // interpolate: the low-rate samples, zero-stuffed, through the same FIR (x M)
        const int Ny = (int) ys.size() / 2; double o = 0;
        for (int j = 0; ph + j * M < Nd; ++j) o += hd[(size_t) (ph + j * M)] * ys[(size_t) ((yw - j + Ny) % Ny)];
        return o * M;
    }

private:
    static constexpr int NL = kTaps;
    double fs = 48000, fsL = 1500, curHi = -1, curLo = -1, curEdge = -1; int M = 32, Nd = 301, xw = 0, dw_ = 0, yw = 0, ph = 0;
    std::vector<double> hd, hl, hlo, wl, xs, ds, ys;
public:
    static double sinc (double x) { return std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x); }
    static double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-12 * s) break; } return s; }
    static double kaiser (int i, int n, double beta) { const double r = n > 1 ? 2.0 * i / (n - 1) - 1.0 : 0.0; return bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel0 (beta); }
};
}
