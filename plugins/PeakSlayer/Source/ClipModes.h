#pragma once
// PEAKSLAYER's clip modes beyond the plain curve:
//   MASK  - a mask clipper (the clipping distortion reshaped, frame by frame, to stay under what the music masks)
//   ERODE (shown as SLAY) - an erosion clipper: soft stage -> a second hard threshold moved per sample by shaped noise -> the ceiling
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ps
{
constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- MASK clipper: the clipping distortion is reshaped, frame by frame,
// so that in every frequency band it stays under what the music itself masks there (the ear can't hear it).
// Each frame (N samples, hop N/4): find the overs (2x oversampled) -> the clipping error's spectrum -> cap every bin at
// the masking threshold of the music around it -> back to time -> what is still over -> ... Passes 1-4 stay under the
// threshold; peaks still over after that get a growing allowance (passes 5-8), placed where it's least audible.
// Latency: N samples (1024 at 44.1/48 kHz), only while MASK is on.
// Both channels go through each FFT together (left as the real part, right as the imaginary part).
class MaskClipper
{
public:
    void prepare (double fs)
    {
        N = fs > 70000.0 ? 2048 : 1024; H = N / 4; M = N * kOs;
        win.resize ((size_t) N); win4.resize ((size_t) M);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / N);
        for (int i = 0; i < M; ++i) win4[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / M);
        const int K = N / 2 + 1;
        for (int c = 0; c < 2; ++c)
        {
            seg[c].assign ((size_t) N, 0.0); ola[c].assign ((size_t) N, 0.0); outQ[c].assign ((size_t) H, 0.0); corr[c].assign ((size_t) N, 0.0);
            cr[c].assign ((size_t) K, 0.0); ci[c].assign ((size_t) K, 0.0); cap[c].assign ((size_t) K, 0.0);
        }
        inCount = 0;
        zr.assign ((size_t) N, 0.0); zi.assign ((size_t) N, 0.0); ur.assign ((size_t) M, 0.0); ui.assign ((size_t) M, 0.0);
        tc.resize ((size_t) M / 2); ts.resize ((size_t) M / 2);
        for (int i = 0; i < M / 2; ++i) { tc[(size_t) i] = std::cos (2.0 * kPi * i / M); ts[(size_t) i] = -std::sin (2.0 * kPi * i / M); }
        // bands a third of a Bark wide, and how a loud band masks its neighbours (Schroeder's spreading function)
        band.resize ((size_t) K);
        auto bark = [] (double f) { return 13.0 * std::atan (0.00076 * f) + 3.5 * std::atan ((f / 7500.0) * (f / 7500.0)); };
        nb = 0;
        for (int k = 0; k < K; ++k) { band[(size_t) k] = (int) (bark (k * fs / N) * 3.0); nb = std::max (nb, band[(size_t) k] + 1); }
        cnt.assign ((size_t) nb, 0); for (int k = 0; k < K; ++k) ++cnt[(size_t) band[(size_t) k]];
        spread.assign ((size_t) (nb * nb), 0.0);
        for (int b = 0; b < nb; ++b)
            for (int j = 0; j < nb; ++j)
            {
                const double dz = (b - j) / 3.0 + 0.474;    // maskee above the masker: -10 dB/Bark; below: about -25 dB/Bark
                const double db = 15.81 + 7.5 * dz - 17.5 * std::sqrt (1.0 + dz * dz);
                spread[(size_t) (b * nb + j)] = db > -60.0 ? std::pow (10.0, db / 10.0) : 0.0;
            }
        // normalise: a flat spectrum's threshold sits right at its own level (MASK dB under it is then the margin)
        norm.assign ((size_t) nb, 1.0);
        for (int b = 0; b < nb; ++b)
        {
            if (cnt[(size_t) b] == 0) continue;
            double s = 0; for (int j = 0; j < nb; ++j) s += spread[(size_t) (b * nb + j)] * cnt[(size_t) j];
            norm[(size_t) b] = 1.0 / s;
        }
        E.assign ((size_t) nb, 0.0); T.assign ((size_t) nb, 0.0);
        rate = fs; tiltSet = 1.0e9; setTilt (tiltNow);
    }
    // (PEAKSLAYER) TILT: where the clipping's correction may go. -1 = dark: the allowance falls 4 dB per octave above
    // 1 kHz and rises below it, so the clipper puts its work lower down (a warmer, less fizzy clip); +1 = bright
    void setTilt (double t)
    {
        tiltNow = t;
        if (std::abs (t - tiltSet) < 1.0e-4 || N <= 0) return;
        tiltSet = t;
        const int K = N / 2 + 1;
        tiltW.assign ((size_t) K, 1.0);
        for (int k = 1; k < K; ++k)
        {
            const double oct = std::log2 (std::max (20.0, k * rate / N) / 1000.0);
            tiltW[(size_t) k] = std::pow (10.0, std::clamp (4.0 * t * oct, -24.0, 24.0) / 20.0);
        }
        tiltW[0] = tiltW.size() > 1 ? tiltW[1] : 1.0;
    }
    int latency() const { return N; }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (seg[c].begin(), seg[c].end(), 0.0); std::fill (ola[c].begin(), ola[c].end(), 0.0); std::fill (outQ[c].begin(), outQ[c].end(), 0.0); }
        inCount = 0;
    }

    // one stereo sample (in place); on = shape, off = a plain delay; c = clip level;
    // maskDb = how far under the masking threshold the error must stay. Returns the input's peak over c (for the meter).
    // (PEAKSLAYER: c = the top clip level, cNeg = the bottom one; they differ when the lines are split)
    double process (double& l, double& r, bool on, double c, double maskDb, double cNeg = -1.0)
    {
        cLo = cNeg > 0.0 ? cNeg : c;
        seg[0][(size_t) (N - H + inCount)] = l; seg[1][(size_t) (N - H + inCount)] = r;
        l = outQ[0][(size_t) inCount]; r = outQ[1][(size_t) inCount];
        if (++inCount == H) { frame (on, c, maskDb); inCount = 0; }
        return std::max (std::abs (seg[0][(size_t) (N - H + (inCount + H - 1) % H)]), std::abs (seg[1][(size_t) (N - H + (inCount + H - 1) % H)])) / c;
    }

private:
    static constexpr int kOs = 2;   // the overs are found at 2x (the limiter after it catches what's left between those)
    int kPasses = 8, kHidden = 4;   // passes in all, and how many stay strictly under the masking threshold
    // in-place radix-2 FFT of size n (a power of two dividing M)
    void fft (std::vector<double>& xr, std::vector<double>& xi, int n, bool inverse)
    {
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
            if (i < j) { std::swap (xr[(size_t) i], xr[(size_t) j]); std::swap (xi[(size_t) i], xi[(size_t) j]); }
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = M / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const double wr = tc[(size_t) (j * step)], wi = inverse ? -ts[(size_t) (j * step)] : ts[(size_t) (j * step)];
                    const size_t a = (size_t) (i + j), b = (size_t) (i + j + half);
                    const double vr = xr[b] * wr - xi[b] * wi, vi = xr[b] * wi + xi[b] * wr;
                    xr[b] = xr[a] - vr; xi[b] = xi[a] - vi; xr[a] += vr; xi[a] += vi;
                }
        }
        if (inverse) for (int i = 0; i < n; ++i) { xr[(size_t) i] /= n; xi[(size_t) i] /= n; }
    }
    // the spectra of the two real signals packed in (xr + j xi) of size n, bin k
    static void split (const std::vector<double>& xr, const std::vector<double>& xi, int n, int k, double s,
                       double& lr, double& li, double& rr, double& ri)
    {
        const size_t a = (size_t) k, b = (size_t) ((n - k) % n);
        lr = 0.5 * s * (xr[a] + xr[b]); li = 0.5 * s * (xi[a] - xi[b]);
        rr = 0.5 * s * (xi[a] + xi[b]); ri = -0.5 * s * (xr[a] - xr[b]);
    }

    void frame (bool on, double c, double maskDb)
    {
        double peak = 0;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < N; ++i) peak = std::max (peak, std::abs (seg[ch][(size_t) i] + ola[ch][(size_t) i]));
        if (on && peak > 0.5 * std::min (c, cLo))   // true peaks can't be more than a few dB over the samples' peaks
        {
            const int K = N / 2 + 1;
            // the masking threshold of this frame's music, per channel
            for (int i = 0; i < N; ++i) { zr[(size_t) i] = win[(size_t) i] * seg[0][(size_t) i]; zi[(size_t) i] = win[(size_t) i] * seg[1][(size_t) i]; }
            fft (zr, zi, N, false);
            const double off = std::pow (10.0, -maskDb / 10.0);
            for (int ch = 0; ch < 2; ++ch)
            {
                std::fill (E.begin(), E.end(), 0.0);
                for (int k = 0; k < K; ++k)
                {
                    double lr, li, rr, ri; split (zr, zi, N, k, 1.0, lr, li, rr, ri);
                    E[(size_t) band[(size_t) k]] += ch == 0 ? lr * lr + li * li : rr * rr + ri * ri;
                }
                for (int b = 0; b < nb; ++b)
                {
                    if (cnt[(size_t) b] == 0) continue;
                    double s = 0; for (int j = 0; j < nb; ++j) s += spread[(size_t) (b * nb + j)] * E[(size_t) j];
                    T[(size_t) b] = s * off * norm[(size_t) b];
                }
                for (int k = 0; k < K; ++k) cap[ch][(size_t) k] = std::sqrt (T[(size_t) band[(size_t) k]]);
                std::fill (cr[ch].begin(), cr[ch].end(), 0.0); std::fill (ci[ch].begin(), ci[ch].end(), 0.0); std::fill (corr[ch].begin(), corr[ch].end(), 0.0);
            }
            // find the overs, shape the error, repeat
            bool touched = false;
            // passes 1-4: only where the music hides it. Peaks still over after that: the allowance grows 6 dB per pass
            // (passes 5-8), so the clipper still does its job, with the extra distortion where it's least audible.
            for (int pass = 0; pass < kPasses; ++pass)
            {
                const double capScale = pass < kHidden ? 1.0 : std::pow (2.0, pass - kHidden + 1);
                // the frame as it stands, 4x oversampled (zero-padded spectrum)
                for (int i = 0; i < N; ++i)
                {
                    zr[(size_t) i] = seg[0][(size_t) i] + ola[0][(size_t) i] + corr[0][(size_t) i];
                    zi[(size_t) i] = seg[1][(size_t) i] + ola[1][(size_t) i] + corr[1][(size_t) i];
                }
                fft (zr, zi, N, false);
                std::fill (ur.begin(), ur.end(), 0.0); std::fill (ui.begin(), ui.end(), 0.0);
                for (int k = 0; k < N / 2; ++k) { ur[(size_t) k] = zr[(size_t) k] * kOs; ui[(size_t) k] = zi[(size_t) k] * kOs; }
                for (int k = 1; k < N / 2; ++k) { ur[(size_t) (M - k)] = zr[(size_t) (N - k)] * kOs; ui[(size_t) (M - k)] = zi[(size_t) (N - k)] * kOs; }
                ur[(size_t) (N / 2)] = ur[(size_t) (M - N / 2)] = 0.5 * zr[(size_t) (N / 2)] * kOs;
                ui[(size_t) (N / 2)] = ui[(size_t) (M - N / 2)] = 0.5 * zi[(size_t) (N / 2)] * kOs;
                fft (ur, ui, M, true);
                bool any = false;
                for (int i = 0; i < M; ++i)
                {
                    const double yl = ur[(size_t) i], yr = ui[(size_t) i];
                    const double dl = yl > c ? c - yl : (yl < -cLo ? -cLo - yl : 0.0);
                    const double dr = yr > c ? c - yr : (yr < -cLo ? -cLo - yr : 0.0);
                    any = any || ((dl != 0.0 || dr != 0.0) && win4[(size_t) i] > 0.02);
                    ur[(size_t) i] = win4[(size_t) i] * dl; ui[(size_t) i] = win4[(size_t) i] * dr;
                }
                if (! any) break;
                touched = true;
                fft (ur, ui, M, false);
                std::fill (zr.begin(), zr.end(), 0.0); std::fill (zi.begin(), zi.end(), 0.0);
                for (int k = 0; k < K; ++k)
                {
                    double e[2][2]; split (ur, ui, M, k, 1.0 / kOs, e[0][0], e[0][1], e[1][0], e[1][1]);
                    double v[2][2];
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        double ar = cr[ch][(size_t) k] + e[ch][0], ai = ci[ch][(size_t) k] + e[ch][1];
                        if (k == 0 || k == N / 2) ai = 0.0;
                        const double m = std::sqrt (ar * ar + ai * ai);
                        const double cp = cap[ch][(size_t) k] * capScale * tiltW[(size_t) k];
                        if (m > cp) { const double g = cp / m; ar *= g; ai *= g; }
                        cr[ch][(size_t) k] = ar; ci[ch][(size_t) k] = ai; v[ch][0] = ar; v[ch][1] = ai;
                    }
                    // pack again: L + j R (each Hermitian)
                    zr[(size_t) k] = v[0][0] - v[1][1]; zi[(size_t) k] = v[0][1] + v[1][0];
                    if (k > 0 && k < N / 2) { zr[(size_t) (N - k)] = v[0][0] + v[1][1]; zi[(size_t) (N - k)] = -v[0][1] + v[1][0]; }
                }
                fft (zr, zi, N, true);
                for (int i = 0; i < N; ++i) { corr[0][(size_t) i] = win[(size_t) i] * zr[(size_t) i]; corr[1][(size_t) i] = win[(size_t) i] * zi[(size_t) i]; }
            }
            if (touched) for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < N; ++i) ola[ch][(size_t) i] += corr[ch][(size_t) i];
        }
        else if (! on) { std::fill (ola[0].begin(), ola[0].end(), 0.0); std::fill (ola[1].begin(), ola[1].end(), 0.0); }
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& s = seg[ch]; auto& o = ola[ch];
            for (int i = 0; i < H; ++i) outQ[ch][(size_t) i] = s[(size_t) i] + o[(size_t) i];
            std::copy (s.begin() + H, s.end(), s.begin()); std::fill (s.end() - H, s.end(), 0.0);
            std::copy (o.begin() + H, o.end(), o.begin()); std::fill (o.end() - H, o.end(), 0.0);
        }
    }

    int N = 1024, H = 256, M = 4096, inCount = 0, nb = 1;
    double rate = 48000.0, tiltNow = 0.0, tiltSet = 1.0e9;
    std::vector<double> tiltW;
    double cLo = 1.0;
    std::vector<double> seg[2], ola[2], outQ[2], corr[2], cr[2], ci[2], cap[2];
    std::vector<double> win, win4, zr, zi, ur, ui, tc, ts, spread, norm, E, T;
    std::vector<int> band, cnt;
};


// ---------------------------------------------------------------- ERODE: the noise that moves the clip threshold.
// Why: a fixed threshold clips every cycle of a tone at the same place, so the clipping corners repeat in step with the
// note, and what folds back over the top of the band does so as tones (aliasing) that belong to no note. Moving the
// threshold at random breaks that repetition: those tones spread into a soft broadband hiss instead ("air").
// It does not remove anything (the same energy is there, as noise): oversampling (HQ) removes most of it first, so a
// small depth does the rest. Per channel, from one shared noise and one of its own (STEREO blends them: shared noise
// keeps the image where it is, its own noise keeps a clipped peak from turning the same on both sides).
class ErodeNoise
{
public:
    void prepare (double fs) { rate = fs; setTilt (tilt); for (auto& s : st) s = {}; }
    // -1 = dark (only slow wobbles of the threshold), 0 = white, +1 = bright (only fast ones)
    void setTilt (float t)
    {
        tilt = t;
        const double fc = t < 0.0f ? 20000.0 * std::pow (0.02, (double) -t) : 20000.0;   // 20 kHz .. 400 Hz
        a = 1.0 - std::exp (-2.0 * kPi * std::min (fc, 0.45 * rate) / rate);
        lpNorm = std::sqrt ((2.0 - a) / a);                    // a one-pole on white noise keeps a / (2 - a) of its power
        hp = std::max (0.0f, t);
    }
    // the next value for each channel: 0..1 (0 = the threshold stays at the ceiling, 1 = it drops by the whole depth)
    void next (float stereo, float* out, int numCh)
    {
        const double shared = white();
        for (int c = 0; c < std::min (numCh, 2); ++c)
        {
            auto& s = st[(size_t) c];
            const double w = (1.0 - stereo) * shared + stereo * white();
            // the colour: a low-pass for dark, the difference of two samples (a high-pass) blended in for bright
            s.lp += a * (w - s.lp);
            double v = s.lp * lpNorm;
            if (hp > 0.0f) { const double d = (w - s.prev) * 0.7071; v = (1.0 - hp) * v + hp * d; }
            s.prev = w;
            out[c] = (float) std::min (1.0, std::abs (v) * 0.8);   // |gaussian-ish| -> mostly 0..1, mean about 0.5
        }
    }
private:
    double white()   // roughly gaussian, unit power (sum of two uniforms, scaled)
    {
        seed = seed * 1664525u + 1013904223u; const double u1 = (double) (seed >> 8) / 16777216.0;
        seed = seed * 1664525u + 1013904223u; const double u2 = (double) (seed >> 8) / 16777216.0;
        return (u1 + u2 - 1.0) * 2.449;
    }
    struct State { double lp = 0, prev = 0; };
    std::array<State, 2> st {};
    std::uint32_t seed = 0x12345u;
    double rate = 48000, a = 1.0, lpNorm = 1.0; float tilt = 0.0f, hp = 0.0f;
};

// ---------------------------------------------------------------- ERODE's curve and its integral (for the anti-aliased clip)
// g(u) for u >= 0: PEAKSLAYER's soft knee (linear to lo = c - w/2, a quadratic bend to c at c + w/2, flat at c), then
// cut flat at the eroded threshold thr (<= c). G(u) = the integral of g from 0 to u. Both sides of zero use the same
// formula (with their own c and thr), and G is even, so (G(x) - G(x')) / (x - x') is the clipped wave's average.
struct ErodeCurve
{
    double c = 1, w = 0, thr = 1;
    double lo() const { return c - 0.5 * w; }
    double hi() const { return c + 0.5 * w; }
    // the soft curve's integral from 0 to u (no threshold)
    double S (double u) const
    {
        const double l = lo();
        if (w < 1.0e-9) return u <= c ? 0.5 * u * u : 0.5 * c * c + c * (u - c);
        if (u <= l) return 0.5 * u * u;
        const double h = hi();
        if (u < h) { const double d = u - l; return 0.5 * u * u - d * d * d / (6.0 * w); }
        const double d = h - l;
        return 0.5 * h * h - d * d * d / (6.0 * w) + c * (u - h);
    }
    // where the soft curve reaches thr
    double uStar() const
    {
        const double l = lo();
        if (w < 1.0e-9) return thr;
        if (thr <= l) return thr;
        if (thr >= c) return hi();
        const double d = w - std::sqrt (std::max (0.0, w * w - 2.0 * w * (thr - l)));
        return l + d;
    }
    double G (double u) const { const double us = uStar(); return u <= us ? S (u) : S (us) + thr * (u - us); }
    double g (double u) const
    {
        const double l = lo();
        double y;
        if (u <= l) y = u; else if (w < 1.0e-9 || u >= hi()) y = c; else { const double d = u - l; y = u - d * d / (2.0 * w); }
        return std::min (y, thr);
    }
};

// ---------------------------------------------------------------- CEILING SMOOTH: the ceiling after the downsampler
// A clipped wave, once band-limited again, rings a little past the ceiling (up to about 1 dB) on nearly every clipped
// cycle. CEILING HARD pins that with a hard clip at the normal rate: the loudest, but that pin brings back aliasing
// (-41 dBc on a 3.7 kHz sine at any oversampling). SMOOTH turns the overshoot down with a look-ahead peak limiter of
// L samples (1 ms): the gain is the lowest needed over 2L samples, averaged over L. Clean (-57..-61 dBc), but as the
// overshoot is on almost every cycle it costs up to ~1 dB of loudness on dense clipped material; L samples of latency.
class PeakGuard
{
public:
    void prepare (double fs, int channels)
    {
        L = std::max (8, (int) std::lround (0.001 * fs));
        nCh = std::max (1, std::min (4, channels));
        for (auto& d : delay) d.assign ((size_t) L, 0.0f);
        req.assign ((size_t) (2 * L), 1.0f); mins.assign ((size_t) L, 1.0f);
        reset();
    }
    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        std::fill (req.begin(), req.end(), 1.0f); std::fill (mins.begin(), mins.end(), 1.0f);
        pos = rpos = mpos = 0; sum = (double) L;
    }
    int latency() const { return L; }
    // one frame of up to 4 channels (in place); `limitCh` = how many of them set the gain (the rest are only delayed)
    // `numX` = how many channels x has
    void process (float* const* x, int numX, int i, float c, int limitCh)
    {
        const int nc = std::min (nCh, numX);
        float pk = 0.0f;
        for (int ch = 0; ch < std::min (limitCh, nc); ++ch) pk = std::max (pk, std::abs (x[ch][i]));
        req[(size_t) rpos] = pk > c ? c / pk : 1.0f; rpos = (rpos + 1) % (2 * L);
        float m = 1.0f; for (float v : req) m = std::min (m, v);              // the lowest over 2L
        sum += (double) m - (double) mins[(size_t) mpos]; mins[(size_t) mpos] = m; mpos = (mpos + 1) % L;
        const float g = (float) std::min (1.0, sum / (double) L);            // averaged over L
        for (int ch = 0; ch < nc; ++ch)
        {
            const float d = delay[(size_t) ch][(size_t) pos]; delay[(size_t) ch][(size_t) pos] = x[ch][i];
            x[ch][i] = ch < limitCh ? std::max (-c, std::min (c, d * g)) : d;
        }
        pos = (pos + 1) % L;
    }
private:
    std::array<std::vector<float>, 4> delay;
    std::vector<float> req, mins;
    int L = 48, nCh = 2, pos = 0, rpos = 0, mpos = 0; double sum = 48.0;
};

// ---------------------------------------------------------------- half a sample of delay, level flat at all frequencies
// (a first-order Thiran allpass). The anti-aliased clip is half a sample late; averaging two samples would line the
// rest up but dull the top (-3 dB at 15.6 kHz, -12 dB at 20 kHz at 48 kHz): this keeps the top as it is.
struct HalfDelay
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x) { constexpr float a = 1.0f / 3.0f; const float y = a * x + x1 - a * y1; x1 = x; y1 = y; return y; }
};

// a delay of n samples (n may change; the line then starts empty)
class DelayLine
{
public:
    void setSize (int n) { len = std::max (1, n + 1); buf.assign ((size_t) len, 0.0f); pos = 0; delay = n; }
    float push (float v)
    {
        if (delay == 0) return v;
        buf[(size_t) pos] = v; const int r = (pos - delay + len) % len; pos = (pos + 1) % len; return buf[(size_t) r];
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
private:
    std::vector<float> buf; int len = 1, pos = 0, delay = 0;
};

// ---------------------------------------------------------------- the transient shaper (IN and OUT)
// Level-independent, no look-ahead, stereo-linked. Two envelope pairs on the louder channel:
//   attack: a fast follower (0.3 ms in) against a slow one (20 ms in): their gap in dB opens at each hit's start
//   and closes over ~20 ms. TRAN turns that part up or down.
//   sustain: a fast-falling follower (8 ms) against a slow-falling one (300 ms): their gap opens as a hit rings
//   out. SUST turns that part up or down.
// The gain is glided over ~0.5 ms, so it doesn't crackle.
class TransientShaper
{
public:
    void prepare (double fs)
    {
        auto co = [fs] (double ms) { return 1.0 - std::exp (-1.0 / (0.001 * ms * fs)); };
        aFast = co (0.3); aSlowAtk = co (20.0); rel = co (40.0);
        aFastRel = co (envMs ("PS_TS_FR", 8.0)); aSlowRel = co (envMs ("PS_TS_SR", 300.0)); aGain = co (0.5);
        sScale = envMs ("PS_TS_SS", 1.2);
        tran.reset (fs, 0.05); sust.reset (fs, 0.05);
        reset();
    }
    void reset() { eF = eS = sF = sS = 0.0; g = 1.0; }
    void setAmounts (float t, float s) { tran.setTargetValue (t); sust.setTargetValue (s); }
    bool idle() const { return tran.getTargetValue() == 0.0f && sust.getTargetValue() == 0.0f && ! tran.isSmoothing() && ! sust.isSmoothing() && std::abs (g - 1.0) < 1.0e-6; }
    // one sample, all channels, in place
    void process (float* const* x, int numCh, int i)
    {
        double a = 0.0;
        for (int c = 0; c < numCh; ++c) a = std::max (a, (double) std::abs (x[c][i]));
        eF += (a > eF ? aFast    : rel) * (a - eF);
        eS += (a > eS ? aSlowAtk : rel) * (a - eS);
        sF += (a > sF ? aFast : aFastRel) * (a - sF);
        sS += (a > sS ? aFast : aSlowRel) * (a - sS);
        const double floor = 1.0e-5;   // -100 dB: no shaping of silence
        const double dT = eF > floor ? std::max (0.0, 20.0 * std::log10 ((eF + floor) / (eS + floor))) : 0.0;
        const double dS = sS > floor ? std::max (0.0, 20.0 * std::log10 ((sS + floor) / (sF + floor))) : 0.0;
        const float t = tran.getNextValue(), s = sust.getNextValue();
        const double gDb = std::clamp (0.6 * t * std::min (dT, 30.0) + sScale * s * std::min (dS, 30.0), -24.0, 18.0);
        const double target = std::pow (10.0, gDb / 20.0);
        g += aGain * (target - g);
        if (t == 0.0f && s == 0.0f && std::abs (g - 1.0) < 1.0e-6) g = 1.0;
        const float gf = (float) g;
        if (gf != 1.0f) for (int c = 0; c < numCh; ++c) x[c][i] *= gf;
    }
private:
    double aFast = 1, aSlowAtk = 1, rel = 1, aFastRel = 1, aSlowRel = 1, aGain = 1;
    double eF = 0, eS = 0, sF = 0, sS = 0, g = 1.0, sScale = 1.0;
    static double envMs (const char* name, double def)   // (tuning hook for the tests)
    {
       #if PS_TEST_HOOKS
        if (auto* v = std::getenv (name)) return std::atof (v);
       #endif
        juce::ignoreUnused (name); return def;
    }
    juce::SmoothedValue<float> tran, sust;
};
} // namespace ps
