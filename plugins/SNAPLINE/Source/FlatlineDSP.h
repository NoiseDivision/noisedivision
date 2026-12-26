#pragma once
// SNAPLINE: clean loudness. Plain C++ (no JUCE), so it can be tested offline.
//
//   input -> GLUE -> UPWARD (lifts the quiet parts) -> TRANSIENTS -> LOW FOCUS -> CLIPPER (4x oversampled, optional)
//         -> GAIN (the push into the limiter) -> LIMITER (true-peak, lookahead, two-stage release) -> safety ceiling -> dither -> output
//
// The limiter: for every sample it estimates the true peak (4x interpolation), works out the gain that keeps it
// under CEILING, holds the lowest of those over the lookahead, lets it come back through a fast and a slow release
// (the slow one only builds up under sustained limiting, so dense material doesn't pump), and smooths the result
// over the lookahead with a moving average. The gain is fully down when the peak arrives and has no corners.
//
// Meters (ITU BS.1770 / EBU R128): momentary, short-term and integrated loudness, true peak, PLR, gain reduction,
// clip and lift amounts, and CLEAN (how little the clipper and limiter change the sound).

#include "Sections.h"
#include "Parts.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>
#include <deque>
#include "SolidDSP.h"     // GLUE: LOUD / MEDIUM / SUBTLE (SOLID's presets)
#include "KnobDSP.h"      // GLUE: CLEAN WIDE (MASTERFUSE's main knob in its CLEAN way, without its limiter)

namespace fl
{
inline bool snapUseSlew = false;
constexpr double kPi = 3.14159265358979323846;

enum class Style { Transparent = 0, Punch = 1, Dense = 2, Safe = 3, Snap = 4 };

struct Settings
{
    double gainDb = 0.0;
    double ceilingDb = -1.0;         // dBTP
    Style style = Style::Transparent;
    bool autoRelease = true;
    double releaseMs = 100.0;        // when not AUTO
    double link = 1.0;               // 0..1
    double transient = 0.0;          // 0..1: TRANSIENTS emphasis (up to +8 dB on the attacks, before the clipper/limiter)
    bool upOn = false;
    double upAmountDb = 3.0;         // most the quiet parts are lifted
    double upBelowDb = 18.0;         // how far under the peaks counts as quiet
    bool clipOn = false;
    double clipDriveDb = 1.5;
    bool clipHard = false;           // (old sessions: see clipMode)
    bool clipMask = false;
    int clipMode = 0;                // 0 CLEAN (a tight knee), 1 SOFT, 2 HARD, 3 MASK, 4 SLAY (the erosion clipper), 5 DRUMS
    // the clipper's drawer (PEAKSLAYER's curves): SHAPE -1 soft .. 0 the mode's own .. +1 hard (CLEAN, DRUMS, SLAY);
    // ASYM: the top (-) or bottom (+) line lower by this much; SLAY: SHRED (dB), TILT, EDGE, STEREO; MASK: TILT
    double clipShape = 0.0, clipAsymDb = 0.0, slayShredDb = 3.0, slayTilt = 0.0, slayEdge = 0.7, slayStereo = 1.0, maskTilt = 0.0;
    // GLUE: a compressor before everything else. 0 LOUD, 1 MEDIUM, 2 SUBTLE (SOLID's presets), 3 CLEAN WIDE (MASTERFUSE, its CLEAN way; MODERN WIDE up to 1.3.2)
    int glueType = 2;
    double glueAmount = 0.0;         // 0..1: dials it in           // MASK: the clipping distortion moved to where the music hides it (+21 ms latency while on)
    double maskDb = 10.0;            // how far under the masking threshold the clipping error stays
    bool truePeak = false;           // sample peak by default (louder); true peak in ADVANCED
    double lookaheadMs = -1.0;       // ADVANCED: < 0 = AUTO (from STYLE), else 0.5..5 ms
    int dither = 0;                  // 0 off, 1 24-bit, 2 16-bit
    bool delta = false;              // hear only what the clipper and limiter take away
    bool bypass = false;             // the untouched input, at the same loudness
    // SNAP (STYLE 5): the gain moves where the wave moves fastest
    double snapTimeMs = 8.0;         // TIME: 0 = CLIP (the gain jumps sample by sample) .. 20 ms (smooth limiting); the lookahead
    double snapAmount = 1.0;         // SNAP: 0 = a plain lookahead limiter, 1 = all of each gain change placed by the wave's slew
    double snapBite = 0.0;           // BITE: how quickly it lets go between peaks, by the music's pitch: high = a few cycles
    nd::PartsRuntime* parts = nullptr;   // SECTIONS - MANUAL: the song's parts (when set and MANUAL: their push, sample-exact)
    double sections = 0.0;           // SECTIONS 0..1: less push into the clipper/limiter where the song is quieter than its loudest part
    double focusPushDb = 0.0;        // LOW FOCUS PUSH: lifts the lows (0..6 dB) only where the limiter has room
    double lowFocus = 0.0;           // LOW FOCUS: -1 (DENSE: the lows evened out) .. 0 (off) .. +1 (TIGHT: the lows' tails and mud down)
    bool snapSmart = false;          // SMART: TIME and BITE chosen moment by moment from what's coming 
    bool snapHigh = false;           // HIGH latency: room for 60 ms of TIME (~70 ms in all)
    // LONG LOWS (short tops, long lows): the part of the gain the lows alone need is held for a bass cycle and let go
    // slowly, so a bass wave is turned down, not squared off; what the tops add stays short. In the limiter (limLows)
    // and before the clipper (clipLows). Old sessions: both off (as before 1.4)
    bool limLows = false, clipLows = false;
};

struct StyleParams { double lookaheadMs, fastMs, slowMs, slowAttackMs; };
inline StyleParams styleParams (Style s)
{
    switch (s)
    {
        case Style::Punch: return { 2.0, 25.0, 350.0, 250.0 };    // short lookahead lets the transient's front through, fast recovery
        case Style::Dense: return { 1.5, 12.0, 200.0, 120.0 };    // quick in, quick out: dense and loud
        case Style::Safe:  return { 5.0, 120.0, 900.0, 400.0 };   // long and gentle, the least distortion
        case Style::Snap:  return { 2.0, 40.0, 400.0, 250.0 };    // (the lookahead is TIME)
        default:           return { 4.0, 60.0, 600.0, 300.0 };    // Transparent
    }
}

// ---------------------------------------------------------------- small building blocks
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

// windowed-sinc low-pass taps (Kaiser), for interpolation and the oversampler
inline std::vector<double> sincTaps (int n, double cutoff /* of the high rate's Nyquist */, double beta)
{
    auto bessel0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    std::vector<double> h ((size_t) n);
    const double m = (n - 1) * 0.5, i0b = bessel0 (beta);
    for (int i = 0; i < n; ++i)
    {
        const double t = i - m;
        const double sinc = t == 0 ? cutoff : std::sin (kPi * cutoff * t) / (kPi * t);
        const double r = t / m;
        h[(size_t) i] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / i0b;
    }
    return h;
}

// ---------------------------------------------------------------- loudness (BS.1770)
class Loudness
{
public:
    void prepare (double fs, int channels)
    {
        nCh = channels;
        auto shelf = [&] (Biquad& b)
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1 + K / Q + K * K;
            b = {}; b.b0 = (Vh + Vb * K / Q + K * K) / a0; b.b1 = 2 * (K * K - Vh) / a0; b.b2 = (Vh - Vb * K / Q + K * K) / a0;
            b.a1 = 2 * (K * K - 1) / a0; b.a2 = (1 - K / Q + K * K) / a0;
        };
        auto hp = [&] (Biquad& b)
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs);
            const double d = 1 + K / Q + K * K;
            b = {}; b.b0 = 1; b.b1 = -2; b.b2 = 1; b.a1 = 2 * (K * K - 1) / d; b.a2 = (1 - K / Q + K * K) / d;
        };
        for (auto& c : k) { shelf (c[0]); hp (c[1]); }
        blockLen = std::max (1, (int) std::lround (0.1 * fs));
        reset();
    }
    void reset()
    {
        for (auto& c : k) { c[0].reset(); c[1].reset(); }
        acc = 0; accN = 0; blocks.fill (0.0); nBlocks = 0; head = 0;
        hist.fill (0.0); histN.fill (0);
        momentary = shortTerm = integrated = -120.0;
    }
    void resetIntegrated() { hist.fill (0.0); histN.fill (0); integrated = -120.0; }

    // one stereo (or mono) sample
    void push (double l, double r)
    {
        double e = 0;
        { const double y = k[0][1].process (k[0][0].process (l)); e += y * y; }
        if (nCh > 1) { const double y = k[1][1].process (k[1][0].process (r)); e += y * y; }
        acc += e; ++accN;
        if (accN >= blockLen) endBlock();
    }

    double momentary = -120.0, shortTerm = -120.0, integrated = -120.0;

private:
    static double lufs (double meanSquare) { return -0.691 + 10.0 * std::log10 (meanSquare + 1e-20); }
    void endBlock()
    {
        blocks[(size_t) head] = acc / accN; head = (head + 1) % 30; nBlocks = std::min (nBlocks + 1, 30);
        acc = 0; accN = 0;
        auto mean = [&] (int n) { n = std::min (n, nBlocks); double s = 0; for (int i = 1; i <= n; ++i) s += blocks[(size_t) ((head - i + 30) % 30)]; return n ? s / n : 0.0; };
        const double m = mean (4);
        momentary = nBlocks >= 1 ? lufs (m) : -120.0;
        shortTerm = lufs (mean (30));
        // integrated: 400 ms blocks every 100 ms into a histogram (0.1 LU bins from -70 to +5), gated -70 then -10
        if (nBlocks >= 4)
        {
            const double l = lufs (m);
            if (l > -70.0)
            {
                const int bin = std::clamp ((int) ((l + 70.0) * 10.0), 0, kBins - 1);
                hist[(size_t) bin] += m; histN[(size_t) bin] += 1;
            }
            double s = 0; long n = 0;
            for (int b = 0; b < kBins; ++b) { s += hist[(size_t) b]; n += histN[(size_t) b]; }
            if (n > 0)
            {
                const double gate = lufs (s / n) - 10.0;
                double s2 = 0; long n2 = 0;
                for (int b = std::max (0, (int) ((gate + 70.0) * 10.0)); b < kBins; ++b) { s2 += hist[(size_t) b]; n2 += histN[(size_t) b]; }
                integrated = n2 > 0 ? lufs (s2 / n2) : -120.0;
            }
        }
    }
    static constexpr int kBins = 750;
    int nCh = 2, blockLen = 4800;
    std::array<std::array<Biquad, 2>, 2> k;
    double acc = 0; int accN = 0;
    std::array<double, 30> blocks {}; int nBlocks = 0, head = 0;
    std::array<double, kBins> hist {}; std::array<long, kBins> histN {};
};

// ---------------------------------------------------------------- 8x true-peak estimate between samples
// (4x, the broadcast minimum, can read up to 0.5 dB low on content near 20 kHz; 8x stays within about 0.1 dB)
class TruePeak
{
public:
    static constexpr int kOver = 8, kTaps = 48;     // taps per phase; delay kTaps/2 samples
    TruePeak()
    {
        const auto h = sincTaps (kTaps * kOver + 1, (1.0 / kOver) * 0.985, 8.0);
        for (int p = 1; p < kOver; ++p)
            for (int t = 0; t < kTaps; ++t) { const int i = t * kOver + p; ph[(size_t) p - 1][(size_t) t] = (i < (int) h.size() ? h[(size_t) i] : 0.0) * kOver; }
    }
    void reset() { hist.fill (0.0); pos = 0; }
    // push x[n]; returns the true peak around x[n - kTaps/2]
    double push (double x)
    {
        hist[(size_t) pos] = x; hist[(size_t) (pos + kTaps)] = x; pos = (pos + 1) % kTaps;
        const double* w = &hist[(size_t) pos];                 // oldest .. newest
        double pk = std::abs (w[kTaps / 2 - 1]);
        for (int p = 0; p < kOver - 1; ++p)
        {
            double s = 0; const auto& c = ph[(size_t) p];
            for (int t = 0; t < kTaps; ++t) s += c[(size_t) t] * w[kTaps - 1 - t];
            pk = std::max (pk, std::abs (s));
        }
        return pk;
    }
private:
    std::array<std::array<double, kTaps>, kOver - 1> ph {};
    std::array<double, kTaps * 2> hist {};
    int pos = 0;
};

// ---------------------------------------------------------------- 4x oversampled clipper (always in the path: constant latency)
// how the clipper's curve is set (PEAKSLAYER's curves). kneeW = the knee's width relative to the line
struct ClipCurve
{
    double kneeW = 0.2, top = 1.0, bottom = 1.0;          // top / bottom: the lines' levels relative to c (ASYM)
    double shred = 1.0 - 0.7079, edge = 0.0, stereo = 1.0; // SLAY: how much of c the noise may take, EDGE, STEREO
    // PEAKSLAYER's SHAPE: -1 = softest (1.5 c wide), 0 = the measured DRUMS curve (0.413 c), +1 = hard. CLEAN = half
    static double kneeFromShape (double sh) { return sh <= 0.0 ? 0.413 + (1.5 - 0.413) * (-sh) : 0.413 * (1.0 - sh); }
};

class OsClipper
{
public:
    static constexpr int kN = 257, kPhaseTaps = 65;  // latency: (kN-1)/2 at 4x, twice = 64 base samples; flat to about 20 kHz
    static constexpr int kLatency = 64;
    OsClipper()
    {
        h = sincTaps (kN, 0.25 * 0.94, 9.0);
        double s = 0; for (double v : h) s += v; for (double& v : h) v /= s;
        for (int p = 0; p < 4; ++p)
            for (int t = 0; t < kPhaseTaps; ++t) { const int i = t * 4 + p; up[p][t] = i < kN ? h[(size_t) i] * 4.0 : 0.0; }
    }
    void reset() { xin.fill (0.0); xu.fill (0.0); raw.fill (0.0); pin = pu = praw = 0; }
    // one base-rate sample; mode 0 pass, 1 soft, 2 hard, 3 clean (a tight knee), 4 slay (eroded);
    // drive = linear gain into the clip, c = clip level
    void prepareSlay (double osRate, std::uint32_t seed)
    {
        nSeed = seed; sSeed = 0x13579u; lastTilt = 1.0e9; dcS = 0.0; dcA = 1.0 - std::exp (-2.0 * kPi * 5.0 / (osRate / 4.0));
        hpA = std::exp (-2.0 * kPi * 250.0 / osRate);
        lpA = 1.0 - std::exp (-2.0 * kPi * 7000.0 / osRate);
        nA = 1.0 - std::exp (-2.0 * kPi * 20000.0 / osRate);
        sl = {};
    }
    // the knee (PEAKSLAYER's curve): straight up to c - w/2, a quadratic bend into c by c + w/2, flat above.
    // w = 0.2 c is CLEAN's tight knee, 0.413 c the DRUMS curve, 0 a hard clip
    static double knee (double a, double c, double wRel = 0.2)
    {
        const double w = wRel * c, l = c - 0.5 * w;
        if (w < 1.0e-9) return std::min (a, c);
        if (a <= l) return a;
        if (a >= c + 0.5 * w) return c;
        const double d = a - l; return a - d * d / (2.0 * w);
    }
    void setSlayTilt (double tilt, double osRate)
    {
        if (std::abs (tilt - lastTilt) < 1.0e-4) return;
        lastTilt = tilt;
        lpA = 1.0 - std::exp (-2.0 * kPi * std::min (7000.0 * std::pow (2.0, 1.3 * tilt), 0.45 * osRate) / osRate);
    }
    double process (double x, int mode, double drive, double c0, double& overMax, const ClipCurve& cv = ClipCurve())
    {
        // off: a plain delay of the same length (untouched, nothing filtered); the oversampler keeps running so switching on is smooth
        const double dry = raw[(size_t) praw]; raw[(size_t) praw] = x; praw = (praw + 1) % kLatency;
        xin[(size_t) pin] = x; xin[(size_t) (pin + kPhaseTaps)] = x; pin = (pin + 1) % kPhaseTaps;
        const double* w = &xin[(size_t) pin];
        double out = 0;
        for (int p = 0; p < 4; ++p)
        {
            double s = 0; for (int t = 0; t < kPhaseTaps; ++t) s += up[p][t] * w[kPhaseTaps - 1 - t];
            if (mode)
            {
                s *= drive;
                const double a = std::abs (s);
                const double c = c0 * (s >= 0.0 ? cv.top : cv.bottom);   // ASYM: this side's line
                if (mode >= 3)
                {
                    if (a > c * (1.0 - 0.5 * cv.kneeW)) overMax = std::max (overMax, a / c);
                    const double plain = std::copysign (knee (a, c, cv.kneeW), s);
                    if (mode != 4) s = plain;   // CLEAN (3) and DRUMS (5): the curve
                    else
                    {
                        // SLAY: the threshold moved down by noise (SHRED: how far under c) wherever the wave is near the
                        // line; only the erosion's own part of the change goes back in, with the lows out (250 Hz) and the
                        // top soft (7 kHz, TILT moves it), as PEAKSLAYER's SLAY. STEREO: 0 = the same noise on both sides,
                        // 1 = each side its own. EDGE: deep in a peak far over the line the threshold comes back up (a
                        // clean flat top), so the crunch sits where the peak goes into and out of the clip
                        nSeed = nSeed * 1664525u + 1013904223u; const double u1 = (double) (nSeed >> 8) / 16777216.0;
                        nSeed = nSeed * 1664525u + 1013904223u; const double u2 = (double) (nSeed >> 8) / 16777216.0;
                        sSeed = sSeed * 1664525u + 1013904223u; const double v1 = (double) (sSeed >> 8) / 16777216.0;
                        sSeed = sSeed * 1664525u + 1013904223u; const double v2 = (double) (sSeed >> 8) / 16777216.0;
                        const double st = std::clamp (cv.stereo, 0.0, 1.0);
                        const double nz = ((1.0 - st) * (v1 + v2 - 1.0) + st * (u1 + u2 - 1.0)) / std::sqrt ((1.0 - st) * (1.0 - st) + st * st);
                        sl.n += nA * (nz * 2.449 - sl.n);
                        const double over = (a - c) / c;
                        const double lift = cv.edge * std::clamp (over / std::max (1.0e-4, 2.0 * cv.shred), 0.0, 1.0);
                        const double thr = c * (1.0 - cv.shred * std::min (1.0, std::abs (sl.n) * 0.8) * (1.0 - lift));
                        const double eroded = std::copysign (std::min (knee (a, c, cv.kneeW), thr), s);
                        const double e = eroded - plain;
                        const double h1 = hpA * (sl.hp1 + e - sl.hx1);  sl.hx1 = e;  sl.hp1 = h1;
                        const double h2 = hpA * (sl.hp2 + h1 - sl.hx2); sl.hx2 = h1; sl.hp2 = h2;
                        sl.lp += lpA * (h2 - sl.lp); sl.lp2 += lpA * (sl.lp - sl.lp2);
                        s = std::clamp (plain + sl.lp2, -c0 * cv.bottom, c0 * cv.top);
                    }
                }
                else if (a > c)
                {
                    overMax = std::max (overMax, a / c);
                    s = std::copysign (c, s);
                }
                else if (mode == 1)
                {
                    const double k = 0.7 * c;
                    if (a > k) s = std::copysign (k + (c - k) * std::tanh ((a - k) / (c - k)), s);
                }
            }
            xu[(size_t) pu] = s; xu[(size_t) (pu + kN)] = s; pu = (pu + 1) % kN;
            if (p == 0)
            {
                // decimate on phase 0, so the latency is a whole number of base samples
                const double* u = &xu[(size_t) pu];
                for (int t = 0; t < kN; ++t) out += h[(size_t) t] * u[kN - 1 - t];
            }
        }
        if (mode && (cv.top != cv.bottom || std::abs (dcS) > 1.0e-12))
        {
            // split lines (ASYM): a lopsided clip leaves an offset in what was clipped; a 5 Hz filter takes it out
            const double err = out - dry * drive;
            dcS += dcA * ((cv.top != cv.bottom ? err : 0.0) - dcS);
            out -= dcS;
        }
        return mode ? out : dry;
    }
private:
    struct Slay { double n = 0, hp1 = 0, hp2 = 0, hx1 = 0, hx2 = 0, lp = 0, lp2 = 0; } sl;
    std::uint32_t nSeed = 0x2468u, sSeed = 0x13579u; double hpA = 0.99, lpA = 0.2, nA = 0.5, lastTilt = 1.0e9, dcS = 0.0, dcA = 0.0;
    std::array<double, kLatency> raw {}; int praw = 0;
    std::vector<double> h;
    std::array<std::array<double, kPhaseTaps>, 4> up {};
    std::array<double, kPhaseTaps * 2> xin {};
    std::array<double, kN * 2> xu {};
    int pin = 0, pu = 0;
};

// sliding minimum over a fixed window (monotonic queue)
class SlidingMin
{
public:
    void setSize (int n) { size = std::max (1, n); vals.assign ((size_t) size + 2, 1.0); idx.assign ((size_t) size + 2, 0); h = t = 0; count = 0; }
    double push (double v)
    {
        const int cap = (int) vals.size();
        while (h != t && vals[(size_t) ((t - 1 + cap) % cap)] >= v) t = (t - 1 + cap) % cap;
        vals[(size_t) t] = v; idx[(size_t) t] = count; t = (t + 1) % cap;
        while (idx[(size_t) h] <= count - size) h = (h + 1) % cap;
        ++count;
        return vals[(size_t) h];
    }
private:
    std::vector<double> vals; std::vector<int64_t> idx; int h = 0, t = 0, size = 1; int64_t count = 0;
};

class MovingAverage
{
public:
    void setSize (int n) { size = std::max (1, n); buf.assign ((size_t) size, 1.0); sum = size; pos = 0; k = 0; }
    double push (double v)
    {
        sum += v - buf[(size_t) pos]; buf[(size_t) pos] = v; pos = (pos + 1) % size;
        if (++k >= 4096) { k = 0; sum = 0; for (double b : buf) sum += b; }   // no drift
        return sum / size;
    }
private:
    std::vector<double> buf; double sum = 1; int size = 1, pos = 0, k = 0;
};

template <typename T>
class Delay
{
public:
    void setSize (int n, T fill = T()) { len = std::max (1, n); buf.assign ((size_t) len, fill); pos = 0; }
    T push (T v) { const T o = buf[(size_t) pos]; buf[(size_t) pos] = v; pos = (pos + 1) % len; return o; }
private:
    std::vector<T> buf; int len = 1, pos = 0;
};



// ---------------------------------------------------------------- LOW FOCUS: the low end's contrast
// The lows (under ~120 Hz) are turned up or down by how loud they are against their own neighbourhood, not against a
// threshold (the idea of Ozone's Low End Focus). Turned right (TIGHT): what is well under the loudest bass around it
// (the tail of an 808, the boom between kicks, the mud under a bass line) goes down, the hits stay: a tighter low end
// that also leaves the limiter less to do. Turned left (DENSE): the loud and the quiet bass come closer together.
// How quickly it moves is picked from the music: fast where the lows are hits (kicks), slow where they are notes.
// The split is linear-phase (four running averages, -6 dB near 120 Hz; the highs are the input minus the lows), so at 0
// the sound comes through untouched and the wave's shape is never phase-turned. The detector runs ahead of the split
// (it reads the input before the split's delay), so the gain is already moving when a kick arrives. +15 ms latency
// (5 for the split, 10 for PUSH's look-ahead).

inline double focusUpMs = 3.0, focusDownMs = 40.0, focusPushMarginDb = 0.5, focusPushRiseMs = 120.0, focusPushHoldMs = 50.0; inline int focusPushEnv = 1;   // (settable by the offline tests)   // LOW FOCUS: how fast its gain rises / falls (settable by the offline tests)
class LowFocus
{
public:
    void prepare (double fs)
    {
        M = std::max (8, (int) std::lround (0.0025 * fs));
        F = 2 * (M - 1);
        for (auto& c : st)
        {
            c = {};
            for (auto& m : c.ma) { m.buf.assign ((size_t) M, 0.0); m.sum = 0.0; }
            c.xd.assign ((size_t) F, 0.0);
        }
        maPos = maCount = xdPos = 0;
        lpA = 1.0 - std::exp (-2.0 * kPi * 150.0 / fs);
        auto co = [fs] (double ms) { return std::exp (-1.0 / (ms * 0.001 * fs)); };
        envAtt = co (1.0); envRelP = co (25.0); envRelS = co (90.0);
        holdP = (int) (0.07 * fs); holdS = (int) (0.22 * fs);
        ctxRelP = co (250.0); ctxRelS = co (700.0);
        trFastC = co (8.0); trSlowC = co (120.0); speedC = co (15.0); speedRelC = co (400.0);
        // PUSH: a 10 ms look-ahead of its own (the lift is in place before the sample it must stay under the ceiling on)
        W = std::max (2, (int) std::lround (0.010 * fs));
        for (auto& c : st) { c.loD.setSize (W - 1); c.xdD.setSize (W - 1); }
        gD.setSize (W - 1, 1.0); pMin.setSize (W); pAvg.setSize (W);
        pushRiseC = co (focusPushRiseMs); pNow = 1.0; pushOutDb = 0.0;
        pkHold = (int) (focusPushHoldMs * 0.001 * fs); pkRelC = co (30.0); pkEnv = 0.0; pkHeld = 0; limitMargin = std::pow (10.0, -focusPushMarginDb / 20.0); gainUpC = co (focusUpMs); gainDnC = co (focusDownMs);
        envP = envS = -120.0; ctxP = ctxS = -120.0; heldP = heldS = 0; trFast = trSlow = 1e-12; speed = 0.5; gDb = 0.0; meterDb = 0.0;
    }
    int latency() const { return F + W - 1; }
    // one stereo sample in, the same sample latency() later out. pushDb: PUSH (0..6 dB); limit: where the limiter starts
    void process (double* x, double amount, double pushDb, double limit)
    {
        // the detector (ahead): the lows of the input as it is now, both sides together (the image stays still)
        double p = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            lp1[c] += lpA * (x[c] - lp1[c]); lp2[c] += lpA * (lp1[c] - lp2[c]);
            p = std::max (p, lp2[c] * lp2[c]);
        }
        const double lvl = 10.0 * std::log10 (p + 1e-14);
        // a hit or a note? the lows' fast level against their slow level
        trFast = p > trFast ? p : trFastC * trFast + (1 - trFastC) * p;
        trSlow = trSlowC * trSlow + (1 - trSlowC) * p;
        const double hit = std::clamp (10.0 * std::log10 ((trFast + 1e-14) / (trSlow + 1e-14)) / 6.0, 0.0, 1.0);
        { const double c = hit > speed ? speedC : speedRelC; speed = c * speed + (1 - c) * hit; }   // 1 = PUNCHY timing, 0 = SMOOTH (a hit sets it at once, it lets go over ~0.4 s)
        // the level of this moment (fast in, the release by the timing) and of its neighbourhood (the loudest of the
        // last ~70 / 220 ms, then falling slowly)
        auto follow = [&] (double& e, double rel) { e = lvl > e ? envAtt * e + (1 - envAtt) * lvl : rel * e + (1 - rel) * lvl; };
        follow (envP, envRelP); follow (envS, envRelS);
        auto ctx = [&] (double& cx, int& held, double e, int hold, double rel)
        {
            if (e >= cx) { cx = e; held = 0; }
            else if (++held > hold) cx = rel * cx + (1 - rel) * e;
        };
        ctx (ctxP, heldP, envP, holdP, ctxRelP); ctx (ctxS, heldS, envS, holdS, ctxRelS);
        const double rel = speed * (envP - ctxP) + (1 - speed) * (envS - ctxS);   // <= 0: how far under its neighbours
        const double ctxNow = speed * ctxP + (1 - speed) * ctxS;
        double want = 0.0;
        const double a = std::clamp (amount, -1.0, 1.0);
        if (ctxNow > -70.0 && a != 0.0)
        {
            const double r = std::min (0.0, rel + 1.5);                // within 1.5 dB of the loudest around: left alone
            if (a > 0.0) want = std::max (-18.0, a * 1.1 * r);          // TIGHT: the further under, the more it goes down
            else         want = std::clamp (-a * -0.6 * (rel + 8.0), -6.0, 6.0);    // DENSE: loud down, quiet up (toward -8 dB)
            want *= std::clamp ((ctxNow + 70.0) / 15.0, 0.0, 1.0);    // and nothing on near-silence
        }
        // quick toward the hit's own gain (TIGHT: back up for a kick; DENSE: down for it), slow away from it (the tails)
        { const bool towardHit = a >= 0.0 ? want > gDb : want < gDb; const double c = towardHit ? gainUpC : gainDnC; gDb = c * gDb + (1 - c) * want; }
        meterDb = 0.999 * meterDb + 0.001 * gDb;
        const double gF = std::pow (10.0, gDb / 20.0);
        // the split (both parts line up with each other here)
        double lo[2], hi[2], xdv[2];
        for (int c = 0; c < 2; ++c)
        {
            auto& s = st[(size_t) c];
            double m = x[c];
            for (auto& ma : s.ma) { const double old = ma.buf[(size_t) maPos]; ma.buf[(size_t) maPos] = m; ma.sum += m - old; m = ma.sum / M; }
            const double xd = s.xd[(size_t) xdPos]; s.xd[(size_t) xdPos] = x[c];
            lo[c] = m; xdv[c] = xd; hi[c] = xd - m;
        }
        // PUSH: lift the lows only as far as this sample still fits under the limiter (both sides): in the gaps
        // between the hits it goes up to PUSH, on a hit (or a bass peak) it stays at 0, so the limiter never has to
        // catch the lift. Held over the look-ahead and eased in, so it's at the right level before each peak, and it
        // comes back up slowly (~120 ms) so it doesn't flutter inside a note.
        const double pMax = std::pow (10.0, std::clamp (pushDb, 0.0, 12.0) / 20.0);
        // the room: under the ceiling, and also under the peak the limiter is already holding down (the loudest of
        // the last ~25 ms): a sample lifted no higher than that doesn't change the limiter's gain
        double lim = limit;
        if (focusPushEnv)
        {
            double e = 0.0;
            for (int c = 0; c < 2; ++c) e = std::max (e, std::abs (hi[c] + gF * lo[c]));
            if (e >= pkEnv) { pkEnv = e; pkHeld = 0; } else if (++pkHeld > pkHold) pkEnv *= pkRelC;
            lim = std::max (limit, pkEnv * limitMargin);
        }
        double target = pMax;
        if (pMax > 1.0)
            for (int c = 0; c < 2; ++c)
            {
                const double L = gF * lo[c], ah = std::abs (hi[c]), aL = std::abs (L);
                if (aL < 1.0e-9) continue;
                const double room = hi[c] * L >= 0.0 ? (lim - ah) / aL : (lim + ah) / aL;
                target = std::min (target, room);
            }
        target = std::clamp (target, 1.0, pMax);
        const double held = pMin.push (target), eased = pAvg.push (held);
        pNow = eased < pNow ? eased : std::min (eased, pushRiseC * pNow + (1.0 - pushRiseC) * eased);
        pushOutDb = 20.0 * std::log10 (pNow);
        const double gTot = gD.push (gF) * pNow;   // FOCUS's own gain, delayed to line up, times the lift
        for (int c = 0; c < 2; ++c)
        {
            auto& s = st[(size_t) c];
            const double l = s.loD.push (lo[c]), xd = s.xdD.push (xdv[c]);
            x[c] = xd + (gTot - 1.0) * l;
        }
        maPos = (maPos + 1) % M; xdPos = (xdPos + 1) % F;
        if (++maCount >= 8192)   // the running sums, recounted now and then (no slow drift)
        {
            maCount = 0;
            for (auto& c : st) for (auto& ma : c.ma) { double t = 0; for (double q : ma.buf) t += q; ma.sum = t; }
        }
    }
    double gainDb() const { return gDb; }        // now (the shaping)
    double pushDbNow() const { return pushOutDb; } // now (the lift)
    double averageDb() const { return meterDb; }  // over the last ~20 ms (the meter)
    double timing() const { return speed; }       // 1 punchy, 0 smooth
private:
    struct MA { std::vector<double> buf; double sum = 0.0; };
    struct Ch { std::vector<double> xd; std::array<MA, 4> ma; Delay<double> loD, xdD; };
    std::array<Ch, 2> st;
    Delay<double> gD; SlidingMin pMin; MovingAverage pAvg;
    int pkHold = 1, pkHeld = 0, W = 2, M = 8, F = 14, maPos = 0, maCount = 0, xdPos = 0, holdP = 1, holdS = 1, heldP = 0, heldS = 0;
    double lp1[2] {}, lp2[2] {}, lpA = 0.0, envAtt = 0, envRelP = 0, envRelS = 0, ctxRelP = 0, ctxRelS = 0, trFastC = 0, trSlowC = 0,
           speedC = 0, speedRelC = 0, pushRiseC = 0, pNow = 1.0, pushOutDb = 0.0, pkEnv = 0.0, pkRelC = 0.0, limitMargin = 1.0, gainUpC = 0, gainDnC = 0, envP = -120, envS = -120, ctxP = -120, ctxS = -120, trFast = 1e-12, trSlow = 1e-12, speed = 0.5, gDb = 0, meterDb = 0;
};

// ---------------------------------------------------------------- SNAP: the gain changes where the wave moves fastest
// A lookahead limiter ramps its gain down evenly over the lookahead (a moving average of the held gain). That ramp
// is a slow gain modulation laid over the wave: on bass it's heard as a bend in the waveform. SNAP spends the same
// change unevenly: each sample of the ramp gets a share in proportion to how fast the wave moves there (its slew:
// the saw's reset, a sine's zero crossings), so most of the change happens in the steep moments, where a change of
// level barely bends the wave. It still lands on the same gain by the peak.
//
// How: the even ramp of a change d made at step k is d * (t - k + 1) / L. Here it is d * (C[t] - C[k-1]) / S_k, where
// C is the running sum of the slews of the samples the gain is applied to and S_k the slew over k's own ramp (known:
// they are in the lookahead). Summed over the changes still ramping, that is h[t-L] + C[t] * A - B with
// A = sum d/S_k and B = sum d * C[k-1] / S_k: two running sums, so it costs the same at any lookahead.
// The slews are shared by both channels (so they move together); each channel has its own changes.
// ---------------------------------------------------------------- LOAD (1.4): what fills the limiter (metering only)
// Reads the limiter's input (after GAIN) and splits it into six bands without turning the phase (running averages;
// the meter has its own delay, the sound doesn't wait for it). Wherever the sound is over the ceiling, each band's part
// of that peak is counted, weighted by how far over it is: its share of the limiting. Next to it, each band's share of
// the loudness (BS.1770's weighting), what 3 dB less of the band would save the limiter (on average, over the whole
// song), how much of the lows' share comes from hits (kicks) or held notes, and how wide the lows are.
class LoadMeter
{
public:
    static constexpr int kBands = 6;
    std::array<std::atomic<float>, kBands> limShare {}, loudShare {}, saveDb {};
    std::atomic<float> heldFrac { 0.0f }, sideDb { -100.0f }, limitedFrac { 0.0f };
    // each band in detail (for the hover readout): its own loudness, peak and crest, the frequency it pushes the limiter
    // at (zero crossings, weighted by its part of each over), held notes against hits, and its width
    std::array<std::atomic<float>, kBands> bandLufs {}, bandPeakDb {}, bandCrest {}, bandFreq {}, bandHeld {}, bandSideDb {};
    std::array<float, kBands + 1> edgesHz {};   // the bands' edges at this rate (0 .. Nyquist)
    std::atomic<bool> resetReq { false };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const double cuts[5] = { 40.0, 120.0, 500.0, 2000.0, 8000.0 };
        int dMax = 0;
        for (int i = 0; i < 5; ++i)
        {
            m[i] = std::max (3, (int) std::lround (0.976 * fs / (kPi * cuts[i])) | 1);
            d[i] = 3 * 2 * (m[i] - 1); dMax = std::max (dMax, d[i]);   // sharpened: 3 H^2 - 2 H^3 (H = four running averages)
        }
        D = dMax;
        for (auto& c : ch)
        {
            for (int i = 0; i < 5; ++i) { for (auto& r : c.run[(size_t) i]) r.setSize (m[i]); c.pad[(size_t) i].setSize (std::max (1, D - d[i])); c.h2d[(size_t) i].setSize (2 * (m[i] - 1)); }
            c.xd.setSize (D);
            for (auto& kb : c.k)
            {
                // BS.1770's two stages, at this rate (as in Loudness)
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
                kb[0] = {}; kb[0].b0 = (Vh + Vb * K / Q + K * K) / a0; kb[0].b1 = 2 * (K * K - Vh) / a0; kb[0].b2 = (Vh - Vb * K / Q + K * K) / a0;
                kb[0].a1 = 2 * (K * K - 1) / a0; kb[0].a2 = (1 - K / Q + K * K) / a0;
                const double f1 = 38.13547087602444, Q1 = 0.5003270373238773, K1 = std::tan (kPi * f1 / fs), d1 = 1 + K1 / Q1 + K1 * K1;
                kb[1] = {}; kb[1].b0 = 1; kb[1].b1 = -2; kb[1].b2 = 1; kb[1].a1 = 2 * (K1 * K1 - 1) / d1; kb[1].a2 = (1 - K1 / Q1 + K1 * K1) / d1;
            }
        }
        fastC = 1.0 - std::exp (-1.0 / (0.005 * fs)); slowC = 1.0 - std::exp (-1.0 / (0.200 * fs));
        edgesHz[0] = 0.0f; for (int i = 0; i < 5; ++i) edgesHz[(size_t) i + 1] = (float) (0.976 * fs / (kPi * m[i])); edgesHz[kBands] = (float) (0.5 * fs);
        {   // zero-crossing windows: several periods of each band's lower edge
            const double win[kBands] = { 0.200, 0.100, 0.030, 0.010, 0.004, 0.002 };
            for (int i = 0; i < kBands; ++i) { zcBuf[(size_t) i].setSize (std::max (2, (int) std::lround (win[i] * fs))); zcLen[(size_t) i] = std::max (2, (int) std::lround (win[i] * fs)); }
        }
        clear();
    }
    void clear()
    {
        A.fill (0.0); E.fill (0.0); S.fill (0.0); W = 0; N = 0; over = 0; hitW = heldW = 0; eM = eS = 0; lowFast = lowSlow = 0;
        R.fill (0.0); Pk.fill (0.0); F.fill (0.0); FW.fill (0.0); Hh.fill (0.0); Hd.fill (0.0); bM.fill (0.0); bS.fill (0.0); bFast.fill (0.0); bSlow.fill (0.0); zc.fill (0); prevSign.fill (0); nAct = 0;
        for (auto* a : { &bandLufs, &bandPeakDb, &bandCrest, &bandFreq, &bandHeld, &bandSideDb }) for (auto& v : *a) v.store (0.0f);
        for (auto& v : limShare) v.store (0.0f);
        for (auto& v : loudShare) v.store (0.0f);
        for (auto& v : saveDb) v.store (0.0f);
        heldFrac.store (0.0f); sideDb.store (-100.0f); limitedFrac.store (0.0f);
    }
    void process (double xl, double xr, double ceil)
    {
        double b[2][kBands], xd[2];
        const double in[2] = { xl, xr };
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch[(size_t) c];
            xd[c] = q.xd.push (in[c]);
            double lp[5];
            for (int i = 0; i < 5; ++i)
            {
                // H applied three times: H^2 after 8 averages, H^3 after 12; 3 H^2 (delayed to line up) - 2 H^3: flatter in
                // the pass band and steeper past the crossover, still without turning the phase
                double v = in[c], h2 = 0;
                for (int k = 0; k < 12; ++k) { v = q.run[(size_t) i][(size_t) k].push (v); if (k == 7) h2 = v; }
                const double sharp = 3.0 * q.h2d[(size_t) i].push (h2) - 2.0 * v;
                lp[i] = D > d[i] ? q.pad[(size_t) i].push (sharp) : sharp;
            }
            b[c][0] = lp[0]; for (int i = 1; i < 5; ++i) b[c][i] = lp[i] - lp[i - 1]; b[c][5] = xd[c] - lp[4];
            for (int i = 0; i < kBands; ++i) { const double kv = q.k[(size_t) i][1].process (q.k[(size_t) i][0].process (b[c][i])); if (std::abs (xd[c]) > 1e-5) E[(size_t) i] += kv * kv; }
        }
        ++N;
        const bool active = std::abs (xd[0]) > 1e-5 || std::abs (xd[1]) > 1e-5;
        if (active) ++nAct;
        double fNow[kBands];
        for (int i = 0; i < kBands; ++i)
        {
            const double m0 = 0.5 * (b[0][i] + b[1][i]), s0 = 0.5 * (b[0][i] - b[1][i]);
            if (active) { R[(size_t) i] += 0.5 * (b[0][i] * b[0][i] + b[1][i] * b[1][i]); bM[(size_t) i] += m0 * m0; bS[(size_t) i] += s0 * s0; }
            Pk[(size_t) i] = std::max (Pk[(size_t) i], std::max (std::abs (b[0][i]), std::abs (b[1][i])));
            const int sg = m0 > 0 ? 1 : (m0 < 0 ? -1 : prevSign[(size_t) i]);
            const double cross = (sg != prevSign[(size_t) i] && prevSign[(size_t) i] != 0) ? 1.0 : 0.0; prevSign[(size_t) i] = sg;
            zc[(size_t) i] += (int) cross - (int) zcBuf[(size_t) i].push (cross);
            fNow[i] = zc[(size_t) i] * fs / (2.0 * zcLen[(size_t) i]);
            const double e = m0 * m0; bFast[(size_t) i] += fastC * (e - bFast[(size_t) i]); bSlow[(size_t) i] += slowC * (e - bSlow[(size_t) i]);
        }
        const double pk = std::max (std::abs (xd[0]), std::abs (xd[1]));
        const int c = std::abs (xd[0]) >= std::abs (xd[1]) ? 0 : 1;
        const double d0 = pk > ceil ? 20.0 * std::log10 (pk / ceil) : 0.0;
        if (pk > ceil)
        {
            ++over; W += d0;
            const double sgn = xd[c] > 0 ? 1.0 : -1.0, inv = 1.0 / std::abs (xd[c]);
            for (int i = 0; i < kBands; ++i)
            {
                const double part = b[c][i] * sgn * inv; A[(size_t) i] += d0 * part;
                const double wgt = d0 * std::max (0.0, part);
                F[(size_t) i] += wgt * fNow[i]; FW[(size_t) i] += wgt;
                if (bFast[(size_t) i] > 2.5 * bSlow[(size_t) i]) Hh[(size_t) i] += wgt; else Hd[(size_t) i] += wgt;
            }
            const double lowPart = std::max (0.0, (b[c][0] + b[c][1]) * sgn * inv) * d0;
            if (lowFast > 2.5 * lowSlow) hitW += lowPart; else heldW += lowPart;
        }
        // 3 dB less of each band: the peak it would leave (both sides), against the ceiling
        if (pk > ceil * 0.7)
            for (int i = 0; i < kBands; ++i)
            {
                const double p2 = std::max (std::abs (xd[0] - 0.29205 * b[0][i]), std::abs (xd[1] - 0.29205 * b[1][i]));
                S[(size_t) i] += d0 - (p2 > ceil ? 20.0 * std::log10 (p2 / ceil) : 0.0);
            }
        {   // the lows: hits or held, and how wide
            const double l0 = b[0][0] + b[0][1], l1 = b[1][0] + b[1][1], e = 0.5 * (l0 * l0 + l1 * l1);
            lowFast += fastC * (e - lowFast); lowSlow += slowC * (e - lowSlow);
            eM += 0.25 * (l0 + l1) * (l0 + l1); eS += 0.25 * (l0 - l1) * (l0 - l1);
        }
    }
    void publish()
    {
        if (resetReq.exchange (false)) { clear(); return; }
        double eTot = 0; for (double v : E) eTot += v;
        for (int i = 0; i < kBands; ++i)
        {
            limShare[(size_t) i].store (W > 0 ? (float) std::max (0.0, A[(size_t) i] / W) : 0.0f);
            loudShare[(size_t) i].store (eTot > 0 ? (float) (E[(size_t) i] / eTot) : 0.0f);
            saveDb[(size_t) i].store (N > 0 ? (float) (S[(size_t) i] / N) : 0.0f);
        }
        heldFrac.store (hitW + heldW > 0 ? (float) (heldW / (hitW + heldW)) : 0.0f);
        for (int i = 0; i < kBands; ++i)
        {
            const double na = (double) std::max<int64_t> (1, nAct);
            bandLufs[(size_t) i].store (E[(size_t) i] > 0 ? (float) (-0.691 + 10.0 * std::log10 (E[(size_t) i] / na)) : -120.0f);
            const double pkDb = 20.0 * std::log10 (Pk[(size_t) i] + 1e-12), rmsDb = 10.0 * std::log10 (R[(size_t) i] / na + 1e-24);
            bandPeakDb[(size_t) i].store ((float) pkDb); bandCrest[(size_t) i].store ((float) (pkDb - rmsDb));
            bandFreq[(size_t) i].store (FW[(size_t) i] > 0 ? (float) (F[(size_t) i] / FW[(size_t) i]) : 0.0f);
            bandHeld[(size_t) i].store (Hh[(size_t) i] + Hd[(size_t) i] > 0 ? (float) (Hd[(size_t) i] / (Hh[(size_t) i] + Hd[(size_t) i])) : -1.0f);
            bandSideDb[(size_t) i].store (bM[(size_t) i] > 1e-12 ? (float) (10.0 * std::log10 ((bS[(size_t) i] + 1e-20) / bM[(size_t) i])) : -100.0f);
        }
        sideDb.store (eM > 1e-12 ? (float) (10.0 * std::log10 ((eS + 1e-20) / eM)) : -100.0f);
        limitedFrac.store (N > 0 ? (float) ((double) over / (double) N) : 0.0f);
    }
private:
    struct Run
    {
        void setSize (int n) { len = std::max (1, n); buf.assign ((size_t) len, 0.0); sum = 0; pos = 0; k = 0; }
        double push (double v) { sum += v - buf[(size_t) pos]; buf[(size_t) pos] = v; pos = (pos + 1) % len; if (++k >= 8192) { k = 0; sum = 0; for (double q : buf) sum += q; } return sum / len; }
        std::vector<double> buf; double sum = 0; int len = 1, pos = 0, k = 0;
    };
    struct Ch { std::array<std::array<Run, 12>, 5> run; std::array<Delay<double>, 5> pad, h2d; Delay<double> xd; std::array<std::array<Biquad, 2>, kBands> k; };
    std::array<Ch, 2> ch;
    std::array<double, kBands> A {}, E {}, S {}, R {}, Pk {}, F {}, FW {}, Hh {}, Hd {}, bM {}, bS {}, bFast {}, bSlow {};
    std::array<Delay<double>, kBands> zcBuf; std::array<int, kBands> zc {}, zcLen {}, prevSign {}; int64_t nAct = 0;
    double fs = 48000, W = 0, hitW = 0, heldW = 0, eM = 0, eS = 0, lowFast = 0, lowSlow = 0, fastC = 0.01, slowC = 0.001;
    int64_t N = 0, over = 0; int m[5] { 373, 125, 29, 7, 3 }, d[5] { 744, 248, 56, 12, 4 }, D = 744;
};

class SnapRamp
{
public:
    void setSize (int look, int ahead)   // look: the ramp's length; ahead: how far the slews run ahead of the gain
    {
        L = std::max (1, look); lead = ahead;
        int cap = 16; while (cap < 2 * (L + lead) + 8) cap <<= 1;
        mask = cap - 1;
        C.assign ((size_t) cap, 0.0); prevX[0] = prevX[1] = 0.0; cNext = 0.0;
        for (auto& c : ch) { c.a.assign ((size_t) cap, 0.0); c.b.assign ((size_t) cap, 0.0); c.h.assign ((size_t) cap, 1.0); c.A = c.B = 0.0; c.hPrev = 1.0; }
        t = 0; sinceExact = 0;
        // fill the slews ahead with a tiny even weight (silence = an even ramp)
        for (int i = 0; i < L + lead; ++i) { cNext += kEps; C[(size_t) (i & mask)] = cNext; }
        written = L + lead - 1;   // the next sample in belongs to gain step L + lead
    }
    // the newest samples into the limiter (they are applied to the gain L + lead steps from now)
    // The cost of a gain change at a sample is (the change x the wave there)^2, against how well the music around it
    // covers it. Spreading a change over the ramp at the least total cost gives each sample a share in proportion to
    // its cover / the wave's size there squared: the wave's own zero crossings, and moments inside and just after a
    // loud hit. (The first version used the slew: on a sine it's the same, but in a mix the steepest moment is often
    // a hat on top of a big bass swing, which is the worst place.)
    void setRate (double fs) { maskDecay = std::exp (-1.0 / (0.015 * fs)); }
    void pushAudio (double x0, double x1)
    {
        const double pw = x0 * x0 + x1 * x1;
        cover = std::max (pw, cover * maskDecay);                    // forward masking: ~15 ms after a hit
        const double q = snapUseSlew ? std::abs (x0 - prevX[0]) + std::abs (x1 - prevX[1]) + kEps
                                     : cover / (pw + 0.01 * cover + 1.0e-12) + kEps;   // (at most 20 dB more weight at a zero crossing)
        prevX[0] = x0; prevX[1] = x1;
        cNext += q; ++written;
        C[(size_t) (written & mask)] = cNext;
    }
    // channel c's held gain at step t -> its ramped gain. Call for both channels, then step()
    double process (int c, double h)
    {
        auto& s = ch[(size_t) c];
        const double d = h - s.hPrev; s.hPrev = h;
        const size_t k = (size_t) (t & mask);
        const double cPrev = C[(size_t) ((t - 1) & mask)], S = std::max (1.0e-30, C[(size_t) ((t + L - 1) & mask)] - cPrev);
        const double a = d / S, b = a * cPrev;
        // leaving the window: step t - L
        const size_t out = (size_t) ((t - L) & mask);
        s.A += a - s.a[out]; s.B += b - s.b[out];
        s.a[out] = 0.0; s.b[out] = 0.0;
        s.a[k] = a; s.b[k] = b; s.h[k] = h;
        const double hOld = s.h[(size_t) ((t - L) & mask)];
        return std::clamp (hOld + C[k] * s.A - s.B, 0.0, 1.0);
    }
    void step()
    {
        ++t;
        if (++sinceExact >= std::max (64, L))   // no drift: the sums again, exactly
        {
            sinceExact = 0;
            for (auto& s : ch)
            {
                s.A = s.B = 0.0;
                for (int64_t k = t - L; k <= t - 1; ++k) { s.A += s.a[(size_t) (k & mask)]; s.B += s.b[(size_t) (k & mask)]; }
            }
        }
    }
private:
    static constexpr double kEps = 1.0e-7;
    struct Ch { std::vector<double> a, b, h; double A = 0, B = 0, hPrev = 1; };
    std::array<Ch, 2> ch;
    std::vector<double> C;
    double prevX[2] { 0, 0 }, cNext = 0, cover = 0, maskDecay = 0.99;
public:
    double coverNow() const { return cover; }
private:
    int64_t t = 0, written = 0; int L = 1, lead = 0, mask = 15, sinceExact = 0;
};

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
    // (from PEAKSLAYER) TILT: where the clipping's correction may go. -1 = dark: the allowance falls 4 dB per octave
    // above 1 kHz and rises below it, so the clipper puts its work lower down (a warmer, less fizzy clip); +1 = bright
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
    double process (double& l, double& r, bool on, double c, double maskDb)
    {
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
        if (on && peak > 0.5 * c)   // true peaks can't be more than a few dB over the samples' peaks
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
                    const double dl = std::abs (yl) > c ? std::copysign (c, yl) - yl : 0.0;
                    const double dr = std::abs (yr) > c ? std::copysign (c, yr) - yr : 0.0;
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
                        const double cp = cap[ch][(size_t) k] * capScale * (tiltW.empty() ? 1.0 : tiltW[(size_t) k]);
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
    std::vector<double> seg[2], ola[2], outQ[2], corr[2], cr[2], ci[2], cap[2];
    std::vector<double> win, win4, zr, zi, ur, ui, tc, ts, spread, norm, E, T;
    std::vector<int> band, cnt;
    double rate = 48000.0, tiltNow = 0.0, tiltSet = 1.0e9; std::vector<double> tiltW;
};

// ---------------------------------------------------------------- the engine
class Engine
{
public:
    // ---- for the editor (relaxed)
    std::atomic<float> grNow { 0 }, grMax { 0 }, clipNow { 0 }, liftNow { 0 };
    std::atomic<float> lufsM { -120 }, lufsS { -120 }, lufsI { -120 }, inLufsS { -120 }, tpMax { -120 }, clean { 100 };
    std::atomic<int> overs { 0 };
    std::atomic<bool> resetMeters { false };
    double dbgGain = 1.0;   // (offline tests) the last sample's gain

    // the WAVE view: one column per slice of time
    // inHi / inLo: the clipper's input before its drive (the CLIP view); lnTop / lnBot: where its lines were then
    struct Column { float hi = 0, lo = 0, gr = 0, clip = 0, lift = 0, inHi = 0, inLo = 0, lnTop = 1, lnBot = 1, inRms = 0, cutFrac = 0; };
    static constexpr int kCols = 2048;   // (more than the widest display: the WAVE and CLIP views fill edge to edge)
    std::array<Column, kCols> cols {};
    std::atomic<int> colWrite { 0 };
    // the SPECTRUM view: mono, into the limiter (after the CLIPPER and GAIN; unclipped) and after
    static constexpr int kScope = 8192;
    std::array<float, kScope> scopePre {}, scopePost {};
    std::atomic<int> scopeWrite { 0 };

    // SNAP's TIME reaches 20 ms (a bass cycle), the other styles 5 ms: the latency is longer only while SNAP is on
    static constexpr double kSnapMaxMs = 20.0, kSnapMaxHighMs = 60.0;
    int maxLookahead (double fs) const { return (int) std::ceil ((snapPath ? (snapHighPath ? kSnapMaxHighMs : kSnapMaxMs) : 5.0) * 0.001 * fs); }
    int latency() const { return glueLat + upLa + llLa + focus.latency() + OsClipper::kLatency + (maskPath ? maskLat : 0) + TruePeak::kTaps / 2 + lookMax; }
    // MASK adds its latency only while it's on: set it before prepare (from the saved settings) or let process() switch it
    void setMaskPath (bool on) { maskPath = on; }
    void setSnapPath (bool on, bool high = false) { snapPath = on; snapHighPath = on && high; }

    void prepare (double sampleRate, int channels)
    {
        fs = sampleRate; nCh = std::clamp (channels, 1, 2);
        lookMax = maxLookahead (fs);
        // GLUE: both compressors ready; MASTERFUSE's oversampler sets a small fixed latency for all of GLUE
        solid.prepare (fs, kGlueChunk);
        // CLEAN WIDE glue: MASTERFUSE's main knob in its CLEAN way (1.1): its crossovers only listen, so the band split
        // doesn't turn the phase of the bass and the mids against each other (a held bass or a vowel about 0.5 dB more peak
        // instead of 2.2), and the limiter after it has less to catch
        fuse.limiterEnabled = false; fuse.airEnabled = true; fuse.cleanSplit = true; fuse.treeOn = false; fuse.prepare (fs);
        glueLat = fuse.getLatency();
        for (auto& d : glueDelay) { d.assign ((size_t) std::max (1, glueLat), 0.0f); }
        glueDelayPos = 0; glueMix = 0.0; glueTypeNow = -1;
        focus.prepare (fs);
        load.prepare (fs);
        // UPWARD's look-ahead and the clipper's LONG LOWS look-ahead: 5 ms each, always (the latency doesn't move with them)
        upLa = (int) std::lround (0.005 * fs); llLa = (int) std::lround (0.005 * fs);
        for (auto& d : upD) { d.setSize (upLa); }
        upPk.setSize (upLa + 1); upAvg.setSize (upLa);
        for (auto& d : llD) { d.setSize (llLa); }
        llAvg.setSize (llLa); llMinL.setSize (llLa + 1); llMinF.setSize (llLa + 1); llHoldN = -1; llEnv = 1.0;
        for (auto& z : llZ) z = { 0.0, 0.0 };
        {   // where the lows end: a 2nd-order Butterworth low-pass at 120 Hz (for measuring only; LOW FOCUS splits there too)
            const double w = 2.0 * kPi * 120.0 / fs, c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678), a0 = 1.0 + al;
            lpB0 = (1.0 - c) * 0.5 / a0; lpB1 = (1.0 - c) / a0; lpA1 = -2.0 * c / a0; lpA2 = (1.0 - al) / a0;
        }
        for (int c = 0; c < 2; ++c) ch[(size_t) c].clip.prepareSlay (4.0 * fs, 0x2468u + 7919u * (std::uint32_t) c);
        switchFadeLen = (int) (0.04 * fs); switchFade = switchFadeLen;
        mclip.prepare (fs);
        maskLat = mclip.latency();
        for (auto& c : ch)
        {
            c.clip.reset(); c.tp.reset();
            c.tpPlain.setSize (TruePeak::kTaps / 2);
            c.audio.setSize (TruePeak::kTaps / 2 + lookMax);
            c.preOs.setSize (OsClipper::kLatency + maskLat); c.preOs.setSize (OsClipper::kLatency + (maskPath ? maskLat : 0));   // (room for both)
            c.pre.setSize (TruePeak::kTaps / 2 + lookMax);
            { const bool m = maskPath; maskPath = true; c.dry.setSize (latency()); maskPath = m; } c.dry.setSize (latency());
            c.fast = c.slow = 0; c.lowEnv = 0; c.lz = { 0.0, 0.0 };
        }
        curLook = -1; limHoldN = -1;
        llRelC = 1.0 - std::exp (-1.0 / (0.040 * fs)); limRelC = std::exp (-1.0 / (0.060 * fs));
        loudOut.prepare (fs, 2); loudIn.prepare (fs, 2);
        sec.prepare (fs);
        upEnv = 1e-9; upRef = -120; upLiftDb = 0; trFast = trSlow = 1e-12;
        gainSm = -1; matchSm = 1;
        colSamples = std::max (1, (int) std::lround (fs * 4.0 / 1060.0)); colN = 0; col = {};   // 4 s across the display (1058 px)
        cleanErr = cleanRef = 0; cleanC = std::exp (-1.0 / (3.0 * fs));
        tpOut[0].reset(); tpOut[1].reset();
        tpMaxLin = 0; grMaxDb = 0;
    }

    void process (float* const* io, int numCh, int n, const Settings& s)
    {
        // longer blocks than GLUE's scratch: in pieces
        if (n > kGlueChunk)
        {
            for (int done = 0; done < n; done += kGlueChunk)
            {
                const int m = std::min (kGlueChunk, n - done);
                float* part[2] = { io[0] + done, io[numCh > 1 ? 1 : 0] + done };
                process (part, numCh, m, s);
            }
            return;
        }
        processGlue (io, numCh, n, s);
        if (resetMeters.exchange (false)) { loudOut.resetIntegrated(); tpMaxLin = 0; grMaxDb = 0; overs.store (0); }
        const auto sp = styleParams (s.style);
        // the lookahead: the whole delay is always lookMax (constant latency); a shorter STYLE lookahead just starts the gain later
        const bool snap = s.style == Style::Snap;
        const bool wantHigh = snap && s.snapHigh;
        if (snap != snapPath || wantHigh != snapHighPath)
        {
            // SNAP or its HIGH latency in or out: the look-ahead's room (and the latency) changes; the
            // delays are re-set and the sound fades back in
            snapPath = snap; snapHighPath = wantHigh;
            lookMax = maxLookahead (fs);
            for (auto& c : ch)
            {
                c.audio.setSize (TruePeak::kTaps / 2 + lookMax); c.pre.setSize (TruePeak::kTaps / 2 + lookMax); c.dry.setSize (latency());
                c.fast = c.slow = 0; c.fastS = c.slowS = 0;
            }
            curLook = -1; switchFade = 0;
        }
        const double lookMs = snap ? (s.snapSmart ? (snapHighPath ? 40.0 : kSnapMaxMs) : std::clamp (s.snapTimeMs, 0.0, snapHighPath ? kSnapMaxHighMs : kSnapMaxMs))
                                   : (s.lookaheadMs > 0 ? s.lookaheadMs : sp.lookaheadMs);
        const int look = std::clamp ((int) std::lround (lookMs * 0.001 * fs), 1, lookMax);
        if (look != curLook || snap != snapWas || s.snapSmart != smartWas)
        {
            curLook = look; snapWas = snap; smartWas = s.snapSmart;
            limHoldN = -1;
            for (auto& c : ch) { c.minHold.setSize (look + 1); c.avg.setSize (look); c.gainDelay.setSize (std::max (1, lookMax - look), 1.0); }
            snapRamp.setSize (look, TruePeak::kTaps / 2); snapRamp.setRate (fs);
            // SMART's short ramp (1.5 ms), delayed to line up with the long one
            lookS = std::clamp ((int) std::lround (0.0015 * fs), 1, look);
            snapRampS.setSize (lookS, TruePeak::kTaps / 2 + (look - lookS)); snapRampS.setRate (fs);
            for (auto& c : ch) { c.minHoldS.setSize (lookS + 1); c.gainDelayS.setSize (std::max (1, lookMax - lookS), 1.0); }
        }
        const double snapAmt = snap ? std::clamp (s.snapAmount, 0.0, 1.0) : 0.0, bite = snap ? std::clamp (s.snapBite, 0.0, 1.0) : 0.0;
        const double pitchC = 1.0 - std::exp (-1.0 / (0.004 * fs));
        {
            auto co = [this] (double ms) { return 1.0 - std::exp (-1.0 / (0.001 * ms * fs)); };
            smLpA = 1.0 - std::exp (-2.0 * kPi * 120.0 / fs); smEnvA = co (60.0);
            smFastAtt = co (1.0); smFastRel = co (30.0); smSlowAtt = co (40.0); smSlowRel = co (300.0);
            smFastMove = co (15.0); smSlowMove = co (180.0); smMidMove = co (60.0); smCoverA = co (400.0);
        }
        const double ceil = std::pow (10.0, std::clamp (s.ceilingDb, -12.0, 0.0) / 20.0);
        const double rel = s.autoRelease ? sp.fastMs : std::max (1.0, s.releaseMs);
        const double fastC = std::exp (-1.0 / (rel * 0.001 * fs));
        const double slowRelC = std::exp (-1.0 / (sp.slowMs * 0.001 * fs)), slowAttC = std::exp (-1.0 / (sp.slowAttackMs * 0.001 * fs));
        const bool useSlow = s.autoRelease;
        const double link = std::clamp (s.link, 0.0, 1.0);
        const double gainTarget = std::pow (10.0, s.gainDb / 20.0);
        if (gainSm < 0) gainSm = gainTarget;
        const double gainC = 1.0 - std::exp (-1.0 / (0.02 * fs));
        const bool maskMode = s.clipOn && s.clipMode == 3;
        if (maskMode != maskPath)
        {
            // MASK in or out of the path: the latency changes (the DAW is told), so the delays are re-set and the sound fades back in
            maskPath = maskMode; mclip.reset();
            for (auto& c : ch) { c.preOs.setSize (OsClipper::kLatency + (maskPath ? maskLat : 0)); c.dry.setSize (latency()); }
            switchFade = 0;
        }
        static const int osMode[6] = { 3, 1, 2, 0, 4, 5 };   // CLEAN, SOFT, HARD, (MASK), SLAY, DRUMS
        const int clipMode = s.clipOn && ! maskMode ? osMode[std::clamp (s.clipMode, 0, 5)] : 0;
        // the drawer: PEAKSLAYER's curve settings
        ClipCurve curve;
        {
            const double sh = std::clamp (s.clipShape, -1.0, 1.0);
            curve.kneeW = s.clipMode == 0 ? 0.5 * ClipCurve::kneeFromShape (sh) : ClipCurve::kneeFromShape (sh);
            const double ag = std::pow (10.0, -std::abs (std::clamp (s.clipAsymDb, -12.0, 12.0)) / 20.0);
            curve.top = s.clipAsymDb < 0.0 ? ag : 1.0; curve.bottom = s.clipAsymDb > 0.0 ? ag : 1.0;
            curve.shred = 1.0 - std::pow (10.0, -std::clamp (s.slayShredDb, 0.0, 12.0) / 20.0);
            curve.edge = std::clamp (s.slayEdge, 0.0, 1.0); curve.stereo = std::clamp (s.slayStereo, 0.0, 1.0);
            for (auto& c : ch) c.clip.setSlayTilt (std::clamp (s.slayTilt, -1.0, 1.0), 4.0 * fs);
            if (maskMode) mclip.setTilt (std::clamp (s.maskTilt, -1.0, 1.0));
        }
        const double drive = std::pow (10.0, (s.clipOn ? s.clipDriveDb : 0.0) / 20.0);
        // upward
        const double envC = std::exp (-1.0 / (0.03 * fs)), refDecay = std::pow (10.0, -1.5 / 20.0 / fs);   // the peak reference falls 1.5 dB/s
        const double liftUpC = std::exp (-1.0 / (0.15 * fs)), liftDownC = std::exp (-1.0 / (0.01 * fs));
        // dither
        const double lsb = s.dither == 2 ? 1.0 / 32768.0 : s.dither == 1 ? 1.0 / 8388608.0 : 0.0;
        const double matchC = 1.0 - std::exp (-1.0 / (0.3 * fs));
        const double trFastA = std::exp (-1.0 / (0.0005 * fs)), trFastR = std::exp (-1.0 / (0.03 * fs));
        const double trSlowA = std::exp (-1.0 / (0.02 * fs)), trSlowR = std::exp (-1.0 / (0.15 * fs));

        // SECTIONS: how far this part of the song sits under the loudest part (the reference, remembered with the
        // session), from the input's loudness before GLUE and GAIN - and how far its low end sits under the strongest
        // low end: a part only counts as quieter if it is quieter in both (loudness alone hears little of the low end,
        // so a drop carried by its bass would read as quiet as a breakdown). The push into the clipper/limiter comes down by
        // up to that much (minus 1 dB of slack): an intro or breakdown isn't driven into the limiter like the drop.
        // Quick back up when the music gets loud (~150 ms: the drop gets its full push), slow down (~2.5 s: it
        // follows the arrangement, not the beat).
        const double secAmt = std::clamp (s.sections, 0.0, 1.0);

        float grBlock = 0, clipBlock = 0;
        for (int i = 0; i < n; ++i)
        {
            gainSm += (gainTarget - gainSm) * gainC;
            double x[2] = { io[0][i], numCh > 1 ? io[1][i] : io[0][i] };
            // (the input meter, BYPASS and DELTA see the sound before GLUE)
            double dryIn[2] = { (double) preGlue[0][(size_t) i], (double) preGlue[1][(size_t) i] };
            loudIn.push (dryIn[0], dryIn[1]);
            {
                // the reference: the loudest 3 s seen (kept with the session; click the readout to start over)
                // SECTIONS: the playing part's GAIN on top of GAIN (sample-exact); the total never under 0 dB (the input level)
                secDb = 0.0; (void) secAmt;
                if (s.parts != nullptr && s.parts->manual.load()) secDb = std::min (-s.parts->tick(), std::max (0.0, s.gainDb));
            }
            const double secG = std::pow (10.0, -secDb / 20.0);
            const double quiet = std::clamp (secDb / 4.0, 0.0, 1.0);   // 0 in the loud parts, 1 where it's 4 dB+ eased off
            // GAIN (and the part's GAIN) is applied after the CLIPPER, right before the limiter: GLUE, UPWARD, TRANSIENTS,
            // LOW FOCUS and the CLIPPER see the mix at its own level, so turning GAIN up only pushes the limiter
            const double push = gainSm * secG;

            // ---- UPWARD: lift what is BELOW dB under the recent peaks, by up to AMOUNT
            {
                const double e = std::max (x[0] * x[0], x[1] * x[1]);
                upEnv = envC * upEnv + (1 - envC) * e;
                const double lvl = 10.0 * std::log10 (upEnv + 1e-20);
                upRef = std::max (lvl, upRef + 20.0 * std::log10 (refDecay));
                double want = 0;
                if (s.upOn && lvl > -70.0 && lvl > upRef - 55.0)
                {
                    const double thr = upRef - s.upBelowDb;
                    want = std::clamp ((thr - lvl) * 0.6, 0.0, s.upAmountDb);
                    // fade out toward silence, so noise floors don't come up
                    const double floorDb = upRef - 55.0;
                    want *= std::clamp ((lvl - floorDb) / 15.0, 0.0, 1.0);
                }
                upLiftDb = want > upLiftDb ? liftUpC * upLiftDb + (1 - liftUpC) * want : liftDownC * upLiftDb + (1 - liftDownC) * want;
                // the look-ahead (1.4): the audio waits 5 ms; the loudest sample of those 5 ms says how far it may be lifted
                // at most (a hit coming gets none: its front isn't lifted with the quiet part before it), and the lift
                // ramps down over the 5 ms, so it's down when the hit arrives
                const double pk = -upPk.push (-std::max (std::abs (x[0]), std::abs (x[1])));
                double cap = 0.0;
                if (s.upOn && pk > 1e-9) cap = std::clamp ((upRef - s.upBelowDb - (20.0 * std::log10 (pk) - 3.0)) * 0.6, 0.0, s.upAmountDb);
                const double g = upAvg.push (std::pow (10.0, std::min (upLiftDb, cap) / 20.0));
                x[0] = upD[0].push (x[0]) * g; x[1] = upD[1].push (x[1]) * g;
            }

            // ---- TRANSIENTS: a fast and a slow envelope; where the fast one jumps ahead (an attack), turn it up
            if (s.transient > 0.0)
            {
                const double e = std::max (x[0] * x[0], x[1] * x[1]);
                trFast = e > trFast ? trFastA * trFast + (1 - trFastA) * e : trFastR * trFast + (1 - trFastR) * e;
                trSlow = e > trSlow ? trSlowA * trSlow + (1 - trSlowA) * e : trSlowR * trSlow + (1 - trSlowR) * e;
                const double diff = std::clamp (10.0 * std::log10 ((trFast + 1e-12) / (trSlow + 1e-12)), 0.0, 16.0);
                const double g = std::pow (10.0, std::min (8.0, diff * 0.75) * s.transient / 20.0);
                x[0] *= g; x[1] *= g;
            }

            // ---- LOW FOCUS (always in the path: at 0 it is a plain 15 ms delay)
            focus.process (x, s.lowFocus, s.focusPushDb, ceil / drive * std::pow (10.0, -focusPushMarginDb / 20.0));
            // ---- LONG LOWS before the clipper: the lows alone measured; a look-ahead gain with a bass cycle's hold turns the
            // whole sound down just enough that the lows stay under the clipper's line, so it clips the tops, not the bass
            double raw[2];
            {
                const double driveLL = quiet > 0.0 ? std::pow (drive, 1.0 - 0.6 * quiet) : drive;
                double lows = 0.0; const double full = std::max (std::abs (x[0]), std::abs (x[1]));
                for (int c = 0; c < 2; ++c)
                {
                    auto& z = llZ[(size_t) c]; const double in = x[c], o = lpB0 * in + z[0];
                    z[0] = lpB1 * in - lpA1 * o + z[1]; z[1] = lpB0 * in - lpA2 * o;
                    lows = std::max (lows, std::abs (o));
                }
                const bool on = s.clipOn && s.clipLows;
                const double aim = 0.891 * ceil * std::min (curve.top, curve.bottom) / driveLL;
                // the lows' need, never more than the whole sound needs over the same stretch (a squared bass's
                // fundamental alone peaks higher than the wave itself)
                const double needL = (on && lows > aim) ? aim / lows : 1.0, needF = (on && full > aim) ? aim / full : 1.0;
                const int hn = llLa + 1 + (int) std::lround (0.020 * fs);
                if (hn != llHoldN) { llMinL.setSize (hn); llMinF.setSize (hn); llHoldN = hn; }
                const double h = std::max (llMinL.push (needL), llMinF.push (needF));
                llEnv = h < llEnv ? h : llEnv + llRelC * (h - llEnv);
                const double g = llAvg.push (llEnv);
                for (int c = 0; c < 2; ++c) { raw[c] = llD[(size_t) c].push (x[c]); x[c] = raw[c] * g; }
            }
            if (i == n - 1) { sectionsDb.store ((float) secDb); sec.publish(); }
            if (i == n - 1) { focusDb.store ((float) focus.averageDb()); focusNowDb.store ((float) focus.gainDb()); focusPushNowDb.store ((float) focus.pushDbNow()); focusTiming.store ((float) focus.timing()); }

            // ---- CLIPPER (oversampled, always in the path)
            double overMax = 1.0, pre[2], r[2], dly[2], rLow[2] = { 1.0, 1.0 };
            // (SECTIONS: in the quiet parts the clipper is eased off too: nothing covers its edge there)
            const double driveNow = quiet > 0.0 ? std::pow (drive, 1.0 - 0.6 * quiet) : drive;
            {
                // the CLIP view: the input as the clipper gets it (before its drive) and the lines it cuts at
                col.inHi = std::max (col.inHi, (float) std::max (x[0], x[1]));
                col.inLo = std::min (col.inLo, (float) std::min (x[0], x[1]));
                col.lnTop = (float) (ceil * curve.top / driveNow); col.lnBot = (float) (ceil * curve.bottom / driveNow);
                colSq += std::max (x[0] * x[0], x[1] * x[1]);
                if (std::max (x[0], x[1]) > col.lnTop || std::min (x[0], x[1]) < -col.lnBot) ++colCut;
            }
            for (int c = 0; c < 2; ++c)
            {
                pre[c] = raw[c] * driveNow;   // what the clipper and limiter start from (for CLEAN and DELTA; LONG LOWS counts as taken away)
                x[c] = ch[(size_t) c].clip.process (x[c], clipMode, driveNow, ceil, overMax, curve);
            }
            // MASK: the oversampled clipper above is a plain delay (no drive applied): drive here, then the shaped clip
            if (maskPath)
            {
                x[0] *= driveNow; x[1] *= driveNow;
                overMax = std::max (overMax, mclip.process (x[0], x[1], true, ceil, s.maskDb));
            }
            clipBlock = std::max (clipBlock, (float) (20.0 * std::log10 (overMax)));
            // ---- GAIN: the push into the limiter
            x[0] *= push; x[1] *= push;
            // pre, delayed by the clipper's latency, to line up with the limiter's input
            for (int c = 0; c < 2; ++c) pre[c] = ch[(size_t) c].preOs.push (pre[c] * push);
            load.process (x[0], x[1], ceil);   // LOAD: metering only

            // ---- LIMITER: required gain from the true peak
            double fastCNow = fastC, biteNow = bite, alpha = 1.0;
            if (snap)
            {
                snapRamp.pushAudio (x[0], x[1]);
                if (s.snapSmart) snapRampS.pushAudio (x[0], x[1]);
                const double xm = 0.5 * (x[0] + x[1]), dx = xm - pitchPrev; pitchPrev = xm;
                pitchE += pitchC * (xm * xm - pitchE); pitchD += pitchC * (dx * dx - pitchD);
                if (s.snapSmart)
                {
                    // SMART: what's coming (this is the limiter's input: it plays out a look-ahead from now).
                    // How much is bass (under ~120 Hz), and how hit-like the rest is (a fast against a slow follower)
                    double lowP = 0, allP = 0, hiP = 0;
                    for (int c = 0; c < 2; ++c)
                    {
                        smLp1[c] += smLpA * (x[c] - smLp1[c]); smLp2[c] += smLpA * (smLp1[c] - smLp2[c]);
                        lowP += smLp2[c] * smLp2[c]; allP += x[c] * x[c]; const double h = x[c] - smLp2[c]; hiP += h * h;
                    }
                    smLowE += smEnvA * (lowP - smLowE); smAllE += smEnvA * (allP - smAllE);
                    smFast += (hiP > smFast ? smFastAtt : smFastRel) * (hiP - smFast);
                    smSlow += (hiP > smSlow ? smSlowAtt : smSlowRel) * (hiP - smSlow);
                    const double bassDom = std::clamp (smLowE / (smAllE + 1e-12), 0.0, 1.0);
                    const double tr = std::clamp (10.0 * std::log10 ((smFast + 1e-12) / (smSlow + 1e-12)) / 12.0, 0.0, 1.0);
                    // long (clean) where it's bass-heavy and steady, short (punchy, loud) on hits in the mids and top
                    const double aT = std::clamp (0.35 + 0.65 * bassDom - 0.7 * tr, 0.0, 1.0);
                    smAlpha += (aT < smAlpha ? smFastMove : smSlowMove) * (aT - smAlpha);
                    smBite += smMidMove * (std::clamp (0.9 * tr, 0.0, 0.9) - smBite);
                    alpha = smAlpha + (1.0 - smAlpha) * 0.6 * quiet; biteNow = smBite * (1.0 - 0.6 * quiet);   // (SECTIONS: cleaner in the quiet parts)
                }
                // BITE: the release follows the music's pitch (from how fast it moves against how loud it is):
                // at full BITE it lets go within ~2 cycles, so highs are handled almost like a clip, bass stays smooth
                double relMs = rel;
                if (biteNow > 0.0)
                {
                    const double f = std::clamp (fs / (2.0 * kPi) * std::sqrt ((pitchD + 1e-24) / (pitchE + 1e-20)), 20.0, 20000.0);
                    relMs = std::exp ((1.0 - biteNow) * std::log (rel) + biteNow * std::log (std::max (0.3, 2000.0 / f)));
                }
                // the release hides under the music: faster while the music around is louder than usual (inside and
                // just after a hit, where the ear misses it), slower where it's exposed
                smCoverSlow += smCoverA * (snapRamp.coverNow() - smCoverSlow);
                relMs /= std::clamp (std::sqrt ((snapRamp.coverNow() + 1e-12) / (smCoverSlow + 1e-12)), 0.6, 2.5);
                fastCNow = std::exp (-1.0 / (relMs * 0.001 * fs));
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[(size_t) c];
                const double pk = s.truePeak ? st.tp.push (x[c]) : std::abs (st.tpPlain.push (x[c]));
                r[c] = pk > ceil ? ceil / pk : 1.0;
                {   // LONG LOWS: how far the lows alone would reach over the ceiling
                    const double in = x[c], o = lpB0 * in + st.lz[0]; st.lz[0] = lpB1 * in - lpA1 * o + st.lz[1]; st.lz[1] = lpB0 * in - lpA2 * o;
                    rLow[c] = std::abs (o) > ceil ? ceil / std::abs (o) : 1.0;
                }
                dly[c] = st.audio.push (x[c]);
            }
            const double rl = std::min (r[0], r[1]), rlLow = std::min (rLow[0], rLow[1]);
            if (const int hn = curLook + 1 + (int) std::lround (0.020 * fs); hn != limHoldN) { for (auto& cc : ch) cc.minHoldL.setSize (hn); limHoldN = hn; }
            double g[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[(size_t) c];
                const double dOwn = -20.0 * std::log10 (r[c]), dLink = -20.0 * std::log10 (rl);
                const double req = std::pow (10.0, -(link * dLink + (1 - link) * dOwn) / 20.0);
                const double held = st.minHold.push (req);
                const double d = -20.0 * std::log10 (held);
                st.fast = std::max (d, fastCNow * st.fast + (1 - fastCNow) * d);
                if (useSlow) st.slow = d > st.slow ? slowAttC * st.slow + (1 - slowAttC) * d : slowRelC * st.slow + (1 - slowRelC) * d;
                else st.slow = 0;
                double env = std::max (st.fast, std::min (st.slow, st.fast + 6.0 * (1.0 - biteNow)));
                {
                    // LONG LOWS: the part of the gain the lows alone need (never more than the whole sound needs) is held for
                    // 20 ms (a bass cycle) and let go over 60 ms, so the gain doesn't ripple inside a bass wave; what the tops
                    // add on top stays short (the fast path above). Off: the hold runs but isn't used (no click switching it)
                    const double reqLow = std::pow (10.0, -(link * -20.0 * std::log10 (rlLow) + (1 - link) * -20.0 * std::log10 (rLow[c])) / 20.0);
                    const double dL = -20.0 * std::log10 (st.minHoldL.push (std::max (req, reqLow)));
                    st.lowEnv = std::max (dL, limRelC * st.lowEnv + (1 - limRelC) * dL);
                    if (s.limLows) env = std::max (env, st.lowEnv);
                }
                const double hg = std::pow (10.0, -env / 20.0);
                double gl = st.avg.push (hg);
                const double amt = s.snapSmart ? 1.0 : snapAmt;
                if (snap) { const double gs = snapRamp.process (c, hg); gl = (1.0 - amt) * gl + amt * gs; }
                g[c] = lookMax > curLook ? st.gainDelay.push (gl) : gl;
                if (snap && s.snapSmart)
                {
                    // SMART's short path: the same, over 1.5 ms; the two gains are blended (each one keeps the peaks
                    // under the ceiling on its own, so any blend of them does too)
                    const double heldS = st.minHoldS.push (req);
                    const double dS = -20.0 * std::log10 (heldS);
                    st.fastS = std::max (dS, fastCNow * st.fastS + (1 - fastCNow) * dS);
                    // LONG LOWS holds the short path too (1.4.1): what the lows alone need stays held through the bass,
                    // what the tops add stays as fast as SMART wants
                    const double hS = std::pow (10.0, -std::max (st.fastS, s.limLows ? st.lowEnv : 0.0) / 20.0);
                    const double gS = st.gainDelayS.push (snapRampS.process (c, hS));
                    g[c] = alpha * g[c] + (1.0 - alpha) * gS;
                }
            }
            if (snap) { snapRamp.step(); if (s.snapSmart) snapRampS.step(); }
            dbgGain = std::min (g[0], numCh > 1 ? g[1] : g[0]);
            if (snap && i == n - 1)
            {
                smartTimeMs.store ((float) (s.snapSmart ? (alpha * curLook + (1.0 - alpha) * lookS) * 1000.0 / fs : curLook * 1000.0 / fs));
                smartBite.store ((float) biteNow);
            }

            double y[2], p[2], out[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[(size_t) c];
                y[c] = dly[c] * g[c];
                if (std::abs (y[c]) > ceil)
                {
                    // safety (rounding). In SNAP it's also the clip at TIME's short end (what the gain can't reach in time)
                    if (snap) snapClip = std::max (snapClip, std::abs (y[c]) / ceil);
                    else if (std::abs (y[c]) > ceil * 1.0001) overs.fetch_add (1, std::memory_order_relaxed);
                    y[c] = std::copysign (ceil, y[c]);
                }
                p[c] = st.pre.push (pre[c]);
                const double err = y[c] - p[c];
                cleanErr = cleanErr * cleanC + err * err; cleanRef = cleanRef * cleanC + p[c] * p[c];
                double o = s.delta ? p[c] - y[c] : y[c];
                const double dIn = st.dry.push (dryIn[c]);
                if (s.bypass) o = dIn * matchSm;
                if (lsb > 0)
                {
                    const double tpdf = (rng() + rng() - 1.0) * lsb;
                    o = std::round ((o + tpdf) / lsb) * lsb;
                }
                out[c] = o;
                grBlock = std::max (grBlock, (float) (-20.0 * std::log10 (std::max (1e-6, g[c]))));
                tpMaxLin = std::max (tpMaxLin, tpOut[(size_t) c].push (y[c]));
            }
            loudOut.push (y[0], y[1]);
            {
                const double want = (loudIn.shortTerm > -70 && loudOut.shortTerm > -70) ? std::pow (10.0, std::clamp (loudOut.shortTerm - loudIn.shortTerm, -24.0, 24.0) / 20.0) : 1.0;
                matchSm += (want - matchSm) * matchC;
            }
            if (switchFade < switchFadeLen)   // after MASK was switched: 20 ms of silence, then 20 ms fading in
            {
                const double f = std::clamp ((switchFade - switchFadeLen * 0.5) / (switchFadeLen * 0.5), 0.0, 1.0);
                out[0] *= f; out[1] *= f; ++switchFade;
            }
            io[0][i] = (float) out[0];
            if (numCh > 1) io[1][i] = (float) out[1];

            // ---- the WAVE view and the SPECTRUM view
            {
                col.hi = std::max (col.hi, (float) std::max (y[0], y[1]));
                col.lo = std::min (col.lo, (float) std::min (y[0], y[1]));
                col.gr = std::max (col.gr, (float) (-20.0 * std::log10 (std::max (1e-6, std::min (g[0], g[1])))));
                col.clip = std::max (col.clip, (float) (20.0 * std::log10 (std::max (overMax, snapClip))));
                clipBlock = std::max (clipBlock, (float) (20.0 * std::log10 (snapClip)));
                snapClip = 1.0;
                col.lift = std::max (col.lift, (float) upLiftDb);
                if (++colN >= colSamples)
                {
                    const int w = colWrite.load (std::memory_order_relaxed);
                    col.inRms = (float) std::sqrt (colSq / std::max (1, colN)); col.cutFrac = (float) colCut / (float) std::max (1, colN);
                    cols[(size_t) (w % kCols)] = col; colWrite.store (w + 1, std::memory_order_release);
                    col = {}; colN = 0; colSq = 0.0; colCut = 0;
                }
                const int sw = scopeWrite.load (std::memory_order_relaxed);
                scopePost[(size_t) (sw % kScope)] = (float) (0.5 * (y[0] + y[1]));
                scopePre[(size_t) (sw % kScope)] = (float) (0.5 * (p[0] + p[1]));
                scopeWrite.store (sw + 1, std::memory_order_release);
            }
        }

        // ---- meters
        grNow.store (grBlock, std::memory_order_relaxed);
        grMaxDb = std::max (grMaxDb, (double) grBlock); grMax.store ((float) grMaxDb, std::memory_order_relaxed);
        clipNow.store (clipBlock, std::memory_order_relaxed);
        liftNow.store ((float) upLiftDb, std::memory_order_relaxed);
        load.publish();
        lufsM.store ((float) loudOut.momentary, std::memory_order_relaxed);
        lufsS.store ((float) loudOut.shortTerm, std::memory_order_relaxed);
        lufsI.store ((float) loudOut.integrated, std::memory_order_relaxed);
        inLufsS.store ((float) loudIn.shortTerm, std::memory_order_relaxed);
        tpMax.store ((float) (20.0 * std::log10 (tpMaxLin + 1e-9)), std::memory_order_relaxed);
        clean.store ((float) std::clamp (100.0 * (1.0 - 2.0 * std::sqrt (cleanErr / (cleanRef + 1e-12))), 0.0, 100.0), std::memory_order_relaxed);
    }

private:
    struct Chan
    {
        OsClipper clip; TruePeak tp; Delay<double> tpPlain, audio, dry, pre, preOs; SlidingMin minHold; MovingAverage avg; Delay<double> gainDelay;
        double fast = 0, slow = 0;
        SlidingMin minHoldS; Delay<double> gainDelayS; double fastS = 0, slowS = 0;   // SMART's short path
        SlidingMin minHoldL; double lowEnv = 0; std::array<double, 2> lz {};          // LONG LOWS in the limiter
    };
    std::array<Chan, 2> ch;
    MaskClipper mclip;
    std::array<TruePeak, 2> tpOut;
    Loudness loudOut, loudIn;
    double fs = 48000; int nCh = 2, lookMax = 240, curLook = -1, maskLat = 1024, switchFade = 1 << 30, switchFadeLen = 1920; bool maskPath = false, snapPath = false;
    double upEnv = 1e-9, upRef = -120, upLiftDb = 0, gainSm = -1, matchSm = 1, secDb = 0.0;
public:
    nd::SectionsRider sec;                           // SECTIONS (calibrated on the drop; its references are saved with the session)
private:
    double trFast = 1e-12, trSlow = 1e-12;

    // ---- GLUE: before everything (and before GAIN, so it sees the mix at its own level)
    static constexpr int kGlueChunk = 2048;
    sd::Engine solid; knobdsp::Processor fuse;
    int glueLat = 0, glueTypeNow = -1, glueDelayPos = 0; double glueMix = 0.0;
    // UPWARD's look-ahead; LONG LOWS (the clipper's stage and the limiter's hold)
    int upLa = 240, llLa = 240, llHoldN = -1, limHoldN = -1;
public: LoadMeter load; private:
    std::array<Delay<double>, 2> upD, llD; SlidingMin upPk, llMinL, llMinF; MovingAverage upAvg, llAvg; double llEnv = 1.0, llRelC = 0.0, limRelC = 0.0;
    std::array<std::array<double, 2>, 2> llZ {}; double lpB0 = 0, lpB1 = 0, lpA1 = 0, lpA2 = 0;
    std::array<std::vector<float>, 2> glueDelay;
    std::array<std::array<float, kGlueChunk>, 2> preGlue {}, glueWet {};
public:
    // (for the editor's meter) how much GLUE turns down now, dB
    std::atomic<float> glueGrDb { 0.0f };
private:
    void processGlue (float* const* io, int numCh, int n, const Settings& s)
    {
        // the untouched input (for the meters, BYPASS and DELTA), and the same delayed by GLUE's fixed latency
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) preGlue[(size_t) c][(size_t) i] = io[c < numCh ? c : 0][i];
        const int type = std::clamp (s.glueType, 0, 3);
        const double amt = std::clamp (s.glueAmount, 0.0, 1.0);
        // on / off and a change of type: a 20 ms fade through the dry, so nothing clicks
        const bool want = amt > 0.0005;
        const double step = (double) n / (0.02 * fs);
        double target = want && type == glueTypeNow ? 1.0 : 0.0;
        if (glueMix <= 0.0 && want && type != glueTypeNow)
        {
            glueTypeNow = type; target = 1.0;
            if (type == 3) fuse.reset(); else solid.reset();
        }
        const double mixFrom = glueMix;
        glueMix = target > glueMix ? std::min (target, glueMix + step) : std::max (target, glueMix - step);
        // the dry, delayed by GLUE's latency
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto& d = glueDelay[(size_t) c];
                const float v = d[(size_t) glueDelayPos]; d[(size_t) glueDelayPos] = preGlue[(size_t) c][(size_t) i];
                glueWet[(size_t) c][(size_t) i] = v;     // (for now: the delayed dry; the wet replaces it below)
            }
            glueDelayPos = (glueDelayPos + 1) % (int) glueDelay[0].size();
        }
        if (mixFrom <= 0.0 && glueMix <= 0.0)
        {
            for (int c = 0; c < numCh; ++c) for (int i = 0; i < n; ++i) io[c][i] = glueWet[(size_t) c][(size_t) i];
            glueGrDb.store (0.0f);
            return;
        }
        // the wet
        std::array<std::array<float, kGlueChunk>, 2> wet;
        for (int c = 0; c < 2; ++c) std::copy (preGlue[(size_t) c].begin(), preGlue[(size_t) c].begin() + n, wet[(size_t) c].begin());
        float gr = 0.0f;
        if (glueTypeNow == 3)
        {
            fuse.setAmount ((float) (amt * 200.0));      // MASTERFUSE's knob 0..100 % (its reference scale is 0..200)
            fuse.process (wet[0].data(), wet[1].data(), n);
            for (float r : fuse.bandReductionDb) gr = std::max (gr, r);
        }
        else
        {
            // SOLID's presets: 2:1, AUTO release unless set. GLUE dials them in through SOLID's own MIX
            sd::Settings ss;
            static const float thr[3] = { 7.3f, 13.5f, 10.0f }, mk[3] = { 7.3f, 0.9f, 4.5f };
            static const int att[3] = { 2, 5, 4 }, rel[3] = { 4, 0, 4 };
            ss.threshold = thr[glueTypeNow]; ss.makeup = mk[glueTypeNow]; ss.attack = att[glueTypeNow]; ss.release = rel[glueTypeNow];
            ss.ratio = 1; ss.mix = (float) amt; ss.oversampling = 0; ss.analog = 0; ss.antiPump = 0;
            solid.setSettings (ss);
            solid.process (wet[0].data(), wet[1].data(), nullptr, nullptr, n);
            gr = -solid.grDb.load();
            // SOLID has no latency here: line it up with GLUE's fixed latency
            for (int c = 0; c < 2; ++c)
            {
                auto& d = glueDelayW[(size_t) c];
                if ((int) d.size() != (int) glueDelay[0].size()) { d.assign (glueDelay[0].size(), 0.0f); }
                int pos = glueDelayWPos;
                for (int i = 0; i < n; ++i) { const float v = d[(size_t) pos]; d[(size_t) pos] = wet[(size_t) c][(size_t) i]; wet[(size_t) c][(size_t) i] = v; pos = (pos + 1) % (int) d.size(); }
                if (c == 1) glueDelayWPos = pos;
            }
        }
        glueGrDb.store (gr * (float) glueMix);
        for (int i = 0; i < n; ++i)
        {
            const double m = mixFrom + (glueMix - mixFrom) * (double) (i + 1) / (double) n;
            for (int c = 0; c < numCh; ++c)
                io[c][i] = (float) (glueWet[(size_t) c][(size_t) i] + m * (wet[(size_t) c][(size_t) i] - glueWet[(size_t) c][(size_t) i]));
        }
    }
    std::array<std::vector<float>, 2> glueDelayW; int glueDelayWPos = 0;

    SnapRamp snapRamp, snapRampS; LowFocus focus; int lookS = 1; bool snapHighPath = false;
    // SMART's view of what's coming (on the limiter's input, which runs ahead of the output by the look-ahead)
    double smLowE = 1e-12, smAllE = 1e-12, smFast = 1e-12, smSlow = 1e-12, smCoverSlow = 1e-12, smLp1[2] {}, smLp2[2] {};
    double smAlpha = 1.0, smBite = 0.0;
    double smLpA = 0, smEnvA = 0, smFastAtt = 0, smFastRel = 0, smSlowAtt = 0, smSlowRel = 0, smFastMove = 0, smSlowMove = 0, smMidMove = 0, smCoverA = 0;
public:
    std::atomic<float> smartTimeMs { 0 }, smartBite { 0 }, focusDb { 0 }, focusNowDb { 0 }, focusPushNowDb { 0 }, sectionsDb { 0 }, focusTiming { 0.5f };   // (the editor's readouts)
private:
    bool snapWas = false, smartWas = false; double pitchPrev = 0, pitchE = 0, pitchD = 0, snapClip = 1.0;
    double cleanErr = 0, cleanRef = 0, cleanC = 0.9999, tpMaxLin = 0, grMaxDb = 0;
    Column col; int colN = 0, colSamples = 245, colCut = 0; double colSq = 0.0;
    std::minstd_rand gen { 1234 };
    double rng() { return std::uniform_real_distribution<double> (0.0, 1.0) (gen); }

};
} // namespace fl
