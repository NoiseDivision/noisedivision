// TARE's engine. No JUCE in here: tests/EngineTest.cpp builds it with a plain compiler.
//
// The chain, in order:
//   in gain (TRIM, and MATCH PAIR's gain)  ->  the WEIGH meter
//   DC filter  ->  polarity and swap  ->  delay  ->  low cut, high cut  ->  bass mono
//   width by band (BANDS, with the phase floor)  ->  width, mono, pan  ->  out gain (GAIN, MUTE)  ->  the output meters  ->  monitor (never saved)
//
// Nothing switched on: every stage is skipped and the output is the input, bit for bit.
#pragma once
#include "TreeWidth.h"
#include "PeakChange.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tare
{
constexpr double kPi = 3.14159265358979323846;
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }
inline double lin2db (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-12)); }
inline double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------------------------------------------- filters
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = { 0, 0 }, z2[2] = { 0, 0 };
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    inline double run (int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void lowpass (double sr, double f, double q = 0.70710678)
    { const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double sr, double f, double q = 0.70710678)
    { const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void lowShelf (double sr, double f, double gainDb)              // RBJ, shelf slope 1
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa), (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void dcBlock (double sr, double f)                               // first order: removes DC, turns the phase of the bass by a degree or two at most
    { const double R = std::exp (-2 * kPi * f / sr); set ((1 + R) / 2, -(1 + R) / 2, 0, 1, -R, 0); }
};

// The two filters of ITU-R BS.1770 (K-weighting), worked out for any sample rate.
struct KWeight
{
    Biquad shelf, hp;
    void prepare (double sr)
    {
        {   const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
            shelf.set ((Vh + Vb * K / Q + K * K), 2 * (K * K - Vh), (Vh - Vb * K / Q + K * K), a0, 2 * (K * K - 1), (1 - K / Q + K * K)); }
        {   const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / sr), a0 = 1 + K / Q + K * K;
            hp.set (a0, -2 * a0, a0, a0, 2 * (K * K - 1), (1 - K / Q + K * K)); }
        reset();
    }
    void reset() { shelf.reset(); hp.reset(); }
    inline double run (int c, double x) { return hp.run (c, shelf.run (c, x)); }
};

// Loudness over the last 400 ms and the last 3 s (K-weighted, both channels), in 100 ms steps.
struct Loudness
{
    KWeight k; double sr = 48000, acc = 0; int hop = 4800, count = 0; float ring[30] = {}; int pos = 0, filled = 0;
    std::atomic<float> shortTerm { -120.0f }, momentary { -120.0f };
    void prepare (double rate) { sr = rate; hop = std::max (1, (int) std::lround (0.1 * sr)); k.prepare (sr); reset(); }
    void reset() { k.reset(); acc = 0; count = 0; pos = 0; filled = 0; std::fill (std::begin (ring), std::end (ring), 0.0f); shortTerm.store (-120.0f); momentary.store (-120.0f); }
    // returns true when a 100 ms step has just been finished; its energy (mean square, both channels summed) is in lastHop
    double lastHop = 0;
    inline bool push (double l, double r)
    {
        const double a = k.run (0, l), b = k.run (1, r); acc += a * a + b * b;
        if (++count < hop) return false;
        lastHop = acc / hop; acc = 0; count = 0; ring[pos] = (float) lastHop; pos = (pos + 1) % 30; filled = std::min (30, filled + 1);
        double s3 = 0, s04 = 0; for (int i = 0; i < 30; ++i) s3 += ring[i]; for (int i = 1; i <= 4; ++i) s04 += ring[(pos - i + 30) % 30];
        shortTerm.store ((float) (-0.691 + 10.0 * std::log10 (std::max (s3 / std::max (1, filled), 1.0e-12))));
        momentary.store ((float) (-0.691 + 10.0 * std::log10 (std::max (s04 / std::min (4, std::max (1, filled)), 1.0e-12))));
        return true;
    }
};

// ---------------------------------------------------------------------------------------------------- small parts
// A 2 x 2 mix of left and right whose four numbers glide to new values over a few milliseconds.
struct Matrix
{
    double cur[4] = { 1, 0, 0, 1 }, tgt[4] = { 1, 0, 0, 1 }, step[4] = { 0, 0, 0, 0 }; int left = 0, rampLen = 480;
    void prepare (double sr) { rampLen = std::max (1, (int) (0.010 * sr)); snap(); }
    void snap() { for (int i = 0; i < 4; ++i) { cur[i] = tgt[i]; step[i] = 0; } left = 0; }
    void aim (double a, double b, double c, double d)
    {
        const double t[4] = { a, b, c, d }; bool same = true; for (int i = 0; i < 4; ++i) same = same && t[i] == tgt[i];
        if (same) return;
        for (int i = 0; i < 4; ++i) { tgt[i] = t[i]; step[i] = (tgt[i] - cur[i]) / rampLen; } left = rampLen;
    }
    inline bool idle() const { return left == 0 && cur[0] == 1 && cur[1] == 0 && cur[2] == 0 && cur[3] == 1; }
    inline void run (double& l, double& r)
    {
        if (left > 0) { for (int i = 0; i < 4; ++i) cur[i] += step[i]; if (--left == 0) for (int i = 0; i < 4; ++i) cur[i] = tgt[i]; }
        const double x = l, y = r; l = cur[0] * x + cur[1] * y; r = cur[2] * x + cur[3] * y;
    }
};

struct Gain
{
    double cur = 1, tgt = 1, step = 0; int left = 0, rampLen = 480;
    void prepare (double sr) { rampLen = std::max (1, (int) (0.010 * sr)); cur = tgt; left = 0; }
    void aim (double g) { if (g == tgt) return; tgt = g; step = (tgt - cur) / rampLen; left = rampLen; }
    inline bool idle() const { return left == 0 && cur == 1.0; }
    inline double next() { if (left > 0) { cur += step; if (--left == 0) cur = tgt; } return cur; }
};

// A stage that fades in and out over 20 ms instead of switching (its filters shift the phase, so a hard switch would click).
struct Fade
{
    double cur = 0, tgt = 0, step = 0;
    void prepare (double sr) { step = 1.0 / std::max (1.0, 0.020 * sr); cur = tgt; }
    void aim (bool on) { tgt = on ? 1.0 : 0.0; }
    inline bool running() const { return cur > 0 || tgt > 0; }
    inline double next() { if (cur < tgt) cur = std::min (tgt, cur + step); else if (cur > tgt) cur = std::max (tgt, cur - step); return cur; }
};

struct Params
{
    double trimDb = 0, gainDb = 0, matchDb = 0;
    bool polL = false, polR = false, swap = false, mono = false, mute = false, dc = false, muteNow = false;
    int panMode = 0;              // 0 balance: one side is turned down. 1 stereo pan: the far side's sound is moved across
    double pan = 0;               // -1 left .. +1 right
    double width = 1;             // 0 mono .. 1 as it is .. 2 wide
    bool bassOn = false; double bassHz = 120; int bassMode = 0;      // 0 sum, 1 left, 2 right, 3 aligned, 4 shelf
    double bassDepthDb = -12;     // SHELF: how far the side is turned down under the frequency
    bool hearLows = false;
    double lowCutHz = 0, highCutHz = 0;     // 0 = off
    int delaySamples = 0;         // 0 or later. "Earlier" is the processor's business: it reports latency instead
    tw::Settings bands;           // BANDS: width by band, with the phase floor (WIDTH then scales every band)
    int monitor = 0;              // 0 off, 1 left, 2 right, 3 mono, 4 side. Never saved.
    bool dim = false;
};

enum { kMeterPeak = 0, kMeterVu, kMeterLufs };

struct Meters
{
    std::atomic<float> inPeak { 0 }, outPeak { 0 };                 // linear, fall back slowly
    std::atomic<float> weighPeakDb { -120 }, weighVuDb { -120 }, weighLufs { -120 };   // after the in gain
    std::atomic<float> outL { -120 }, outR { -120 }, corr { 0 };   // RMS of each side in dB, and how well they agree (-1..+1)
    std::atomic<float> inLufs { -120 }, outLufs { -120 };           // short-term, for MATCH PAIR
    std::atomic<float> dcOffset { 0 };                              // the input's standing offset (linear)
    std::atomic<float> peakDb { 0 }; std::atomic<bool> peakOk { false };   // PEAK: how much higher TARE leaves the peaks over the loudness, TRIM and GAIN left out (last 10 s)
    std::atomic<float> tpInDb { -120 }, tpOutDb { -120 };                  // the true peak going in and going out (last 10 s), for MATCH PAIR
    std::atomic<float> bandHeld[tw::kBands] { {0}, {0}, {0}, {0}, {0} };   // BANDS: how much width the phase floor is holding back, per band
    std::atomic<float> bandAgree[tw::kBands] { {1}, {1}, {1}, {1}, {1} };  // and how well left and right agree in each band now
};

// ---------------------------------------------------------------------------------------------------- TARE: weigh the loudest part
// While it listens it keeps one number per 100 ms. The result:
//   LUFS  the gated loudness of BS.1770 (quiet stretches and silence are left out)
//   VU    the level that 95 % of the sounding steps stay under
//   PEAK  the highest peak
struct Learner
{
    static constexpr int kMax = 6000;                    // ten minutes
    std::vector<float> kE, vu; std::vector<double> tmp; int n = 0; double peak = 0; bool on = false;      // (tmp: so that working out the result never asks for memory)
    void prepare() { kE.assign (kMax, 0.0f); vu.assign (kMax, -120.0f); tmp.assign (kMax, 0.0); n = 0; peak = 0; on = false; }
    void start() { n = 0; peak = 0; on = true; }
    void step (double kEnergy, double vuDb) { if (on && n < kMax) { kE[(size_t) n] = (float) kEnergy; vu[(size_t) n] = (float) vuDb; ++n; } }
    double seconds() const { return 0.1 * n; }
    // the measured level in dB, or -200 when there was not enough sound
    double result (int mode)
    {
        if (mode == kMeterPeak) return peak > 1.0e-6 ? lin2db (peak) : -200.0;
        if (mode == kMeterVu)
        {
            int c = 0; for (int i = 0; i < n; ++i) if (vu[(size_t) i] > -60.0f) tmp[(size_t) c++] = vu[(size_t) i];
            if (c < 5) return -200.0;
            std::sort (tmp.begin(), tmp.begin() + c); return tmp[(size_t) std::min (c - 1, (int) (0.95 * c))];
        }
        // 400 ms blocks, a new one every 100 ms; first everything under -70 LUFS is dropped, then everything more than 10 LU under the mean of the rest
        if (n < 4) return -200.0;
        const int nb = n - 3;
        for (int i = 3; i < n; ++i) tmp[(size_t) (i - 3)] = 0.25 * ((double) kE[(size_t) i] + kE[(size_t) i - 1] + kE[(size_t) i - 2] + kE[(size_t) i - 3]);
        auto lk = [] (double e) { return -0.691 + 10.0 * std::log10 (std::max (e, 1.0e-12)); };
        double s = 0; int c = 0; for (int i = 0; i < nb; ++i) if (lk (tmp[(size_t) i]) > -70.0) { s += tmp[(size_t) i]; ++c; }
        if (c == 0) return -200.0;
        const double rel = lk (s / c) - 10.0; s = 0; c = 0; for (int i = 0; i < nb; ++i) if (lk (tmp[(size_t) i]) > -70.0 && lk (tmp[(size_t) i]) > rel) { s += tmp[(size_t) i]; ++c; }
        return c > 0 ? lk (s / c) : -200.0;
    }
};

// ---------------------------------------------------------------------------------------------------- FLIP CHECK
// Two takes of the same source (m: this track as it comes in, s: the other one): which polarity, and what shift of this
// track, gives the fullest sum? lag > 0: this track should come that many samples later. lag < 0: earlier.
// curLag, curFlip: what the track is set to now. gainDb says how much fuller the best setting is than that one.
struct FlipResult { bool valid = false, flip = false; int lag = 0; double gainDb = 0, match = 0; };
inline FlipResult analyseFlip (const float* m, const float* s, int n, int maxLag, int curLag = 0, bool curFlip = false)
{
    FlipResult r; if (n < 4 * maxLag + 64) return r;
    double em = 0, es = 0; const int a = maxLag, b = n - maxLag;
    for (int i = a; i < b; ++i) { em += (double) m[i] * m[i]; es += (double) s[i] * s[i]; }
    if (em < 1.0e-7 * (b - a) || es < 1.0e-7 * (b - a)) return r;         // one of them is (nearly) silent
    curLag = std::max (-maxLag, std::min (maxLag, curLag));
    double best = 0, cNow = 0; int bestLag = 0;
    for (int d = -maxLag; d <= maxLag; ++d)
    {
        double c = 0; for (int i = a; i < b; ++i) c += (double) m[i] * s[i + d];
        if (d == curLag) cNow = curFlip ? -c : c;
        if (std::abs (c) > std::abs (best)) { best = c; bestLag = d; }
    }
    r.valid = true; r.match = std::abs (best) / std::sqrt (em * es);
    const double now = em + es + 2 * cNow, then = em + es + 2 * std::abs (best);
    r.gainDb = 10.0 * std::log10 (std::max (then, 1.0e-12) / std::max (now, 1.0e-6 * (em + es)));
    r.lag = bestLag; r.flip = best < 0;
    // too little in common to advise anything, or so little to gain that the track is left as it is
    if (r.match < 0.2 || r.gainDb < 0.05) { r.flip = curFlip; r.lag = curLag; r.gainDb = 0; }
    return r;
}

// ---------------------------------------------------------------------------------------------------- the engine
class Engine
{
public:
    Params p; Meters meters; Learner learner; int meterMode = kMeterLufs;

    void prepare (double rate, int /*maxBlock*/)
    {
        sr = rate; const int cap = (int) (0.060 * sr) + 64; int n = 1; while (n < cap) n <<= 1;
        dl[0].assign ((size_t) n, 0.0); dl[1].assign ((size_t) n, 0.0); dmask = n - 1; dw = 0;
        pre.prepare (sr); post.prepare (sr); mon.prepare (sr); gIn.prepare (sr); gOut.prepare (sr); gDim.prepare (sr);
        fBass.prepare (sr); fLow.prepare (sr); fHigh.prepare (sr); fDc.prepare (sr); fHear.prepare (sr); fTree.prepare (sr); tree.prepare (sr); stagePk.prepare (sr); tpIn.prepare (sr); tpOut.prepare (sr);
        loudWeigh.prepare (sr); loudIn.prepare (sr); loudOut.prepare (sr); learner.prepare();
        vuA = std::exp (-1.0 / (0.3 * sr)); corrA = std::exp (-1.0 / (0.3 * sr)); pkFall = std::exp (-1.0 / (1.2 * sr)); envA = std::exp (-1.0 / (0.25 * sr)); dcA = std::exp (-1.0 / (1.0 * sr));
        xfLen = std::max (1, (int) (0.020 * sr)); sgnStep = 1.0 / std::max (1.0, 0.030 * sr);
        lastBassHz = lastLow = lastHigh = -1; lastDepth = 1e9; reset(); first = true;
    }
    void reset()
    {
        std::fill (dl[0].begin(), dl[0].end(), 0.0); std::fill (dl[1].begin(), dl[1].end(), 0.0);
        for (auto* b : { &dcF, &lc, &hc, &lp1, &lp2, &hp1, &hp2, &sHp1, &sHp2, &sShelf }) b->reset();
        loudWeigh.reset(); loudIn.reset(); loudOut.reset(); tree.reset(); stagePk.reset(); tpIn.reset(); tpOut.reset();
        vuE = 0; ll = rr = lr = 0; inPk = outPk = wPk = 0; el = er = em = ec = 0; sgn = 1; sgnTgt = 1; bassG = 1; dcEst = 0;
        delayCur = delayFrom = p.delaySamples; xf = 0;
    }
    int learnedSeconds10() const { return learner.n; }

    bool measureIn = false, measureOut = false;      // MATCH PAIR: AFTER needs the true peak going in, BEFORE the one going out
    void process (float* L, float* R, int n)
    {
        update();
        const bool learning = learner.on;
        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            {   const double a = std::max (std::abs (l), std::abs (r)); inPk = std::max (a, inPk * pkFall); dcEst = dcA * dcEst + (1 - dcA) * 0.5 * (l + r); }
            loudIn.push (l, r); if (measureIn) tpIn.push (l, r);

            // in gain, and the scale
            if (! gIn.idle()) { const double g = gIn.next(); l *= g; r *= g; }
            const double pl = l, pr = r;
            {
                const double a = std::max (std::abs (l), std::abs (r)); wPk = std::max (a, wPk * pkFall); if (learning && a > learner.peak) learner.peak = a;
                vuE = vuA * vuE + (1 - vuA) * 0.5 * (l * l + r * r);
                if (loudWeigh.push (l, r)) learner.step (loudWeigh.lastHop, vuDb());
            }

            if (fDc.running()) { const double m = fDc.next(), a = dcF.run (0, l), b = dcF.run (1, r); l += m * (a - l); r += m * (b - r); }
            if (! pre.idle()) pre.run (l, r);

            // delay (a change of the time is crossfaded)
            if (delayCur > 0 || delayFrom > 0 || xf > 0)
            {
                dl[0][(size_t) dw] = l; dl[1][(size_t) dw] = r;
                double a = dl[0][(size_t) ((dw - delayCur) & dmask)], b = dl[1][(size_t) ((dw - delayCur) & dmask)];
                if (xf > 0)
                {   const double t = (double) xf / xfLen, a0 = dl[0][(size_t) ((dw - delayFrom) & dmask)], b0 = dl[1][(size_t) ((dw - delayFrom) & dmask)];
                    a += t * (a0 - a); b += t * (b0 - b); if (--xf == 0) delayFrom = delayCur; }
                dw = (dw + 1) & dmask; l = a; r = b;
            }

            if (fLow.running())  { const double m = fLow.next(),  a = lc.run (0, l), b = lc.run (1, r); l += m * (a - l); r += m * (b - r); }
            if (fHigh.running()) { const double m = fHigh.next(), a = hc.run (0, l), b = hc.run (1, r); l += m * (a - l); r += m * (b - r); }

            // bass mono: split at the crossover, make the lows one signal, put the highs back
            if (fBass.running() || fHear.running())
            {
                const double lowL = lp2.run (0, lp1.run (0, l)), lowR = lp2.run (1, lp1.run (1, r)), hiL = hp2.run (0, hp1.run (0, l)), hiR = hp2.run (1, hp1.run (1, r));
                double mlow;
                if (bassMode == 1) mlow = lowL; else if (bassMode == 2) mlow = lowR;
                else if (bassMode == 3)
                {   // ALIGNED: if the two sides' lows are opposed, one is turned round before they are added, and what a part-way
                    // disagreement still takes away is made up, so the bass keeps the level it had
                    el = envA * el + (1 - envA) * lowL * lowL; er = envA * er + (1 - envA) * lowR * lowR; ec = envA * ec + (1 - envA) * lowL * lowR;
                    const double cn = ec / std::sqrt (std::max (el * er, 1.0e-30));
                    if (cn < -0.15) sgnTgt = -1; else if (cn > 0.15) sgnTgt = 1;
                    if (sgn < sgnTgt) sgn = std::min (sgnTgt, sgn + sgnStep); else if (sgn > sgnTgt) sgn = std::max (sgnTgt, sgn - sgnStep);
                    const double m0 = 0.5 * (lowL + sgn * lowR); em = envA * em + (1 - envA) * m0 * m0;
                    const double want = clampd (std::sqrt (0.5 * (el + er) / std::max (em, 1.0e-30)), 1.0, 2.0);
                    bassG += (1 - envA) * 4.0 * (want - bassG); mlow = (el + er > 1.0e-14 ? bassG : 1.0) * m0;
                }
                else mlow = 0.5 * (lowL + lowR);
                const double m = fBass.next(), h = fHear.next();
                double yl = mlow + (1 - h) * hiL, yr = mlow + (1 - h) * hiR; const double mix = std::max (m, h);
                // SUM and SHELF work on the side only: the middle passes untouched, so mono sound is never phase-turned.
                // SUM takes the side away under the frequency; SHELF turns it down by DEPTH. (HEAR still plays the lows' sum.)
                {
                    const double mid = 0.5 * (l + r), side = 0.5 * (l - r);
                    const double s2 = bassMode == 4 ? sShelf.run (0, side) : sHp2.run (0, sHp1.run (0, side));
                    if (bassMode == 0 || bassMode == 4)
                    { const double hl = 0.5 * (lowL + lowR); yl = (1 - h) * (mid + s2) + h * hl; yr = (1 - h) * (mid - s2) + h * hl; }
                }
                l += mix * (yl - l); r += mix * (yr - r);
            }

            // width by band: only the side, the middle untouched (see TreeWidth.h)
            if (fTree.running())
            {   const double m = fTree.next(), mid = 0.5 * (l + r), s2 = tree.process (mid, 0.5 * (l - r));
                l += m * (mid + s2 - l); r += m * (mid - s2 - r); }

            if (! post.idle()) post.run (l, r);
            stagePk.push (pl, pr, l, r);      // PEAK: everything between TRIM and GAIN
            if (! gOut.idle()) { const double g = gOut.next(); l *= g; r *= g; }

            // what goes on down the chain: meters
            {
                const double a = std::max (std::abs (l), std::abs (r)); outPk = std::max (a, outPk * pkFall);
                ll = corrA * ll + (1 - corrA) * l * l; rr = corrA * rr + (1 - corrA) * r * r; lr = corrA * lr + (1 - corrA) * l * r;
                loudOut.push (l, r); if (measureOut) tpOut.push (l, r);
            }

            if (! mon.idle()) mon.run (l, r);
            if (! gDim.idle()) { const double g = gDim.next(); l *= g; r *= g; }
            L[i] = (float) l; R[i] = (float) r;
        }
        if (fBass.cur == 0 && fBass.tgt == 0 && fHear.cur == 0 && fHear.tgt == 0 && bassLive) { for (auto* b : { &lp1, &lp2, &hp1, &hp2, &sHp1, &sHp2, &sShelf }) b->reset(); el = er = em = ec = 0; bassG = 1; bassLive = false; }
        if (fLow.cur == 0 && fLow.tgt == 0)  lc.reset();
        if (fHigh.cur == 0 && fHigh.tgt == 0) hc.reset();
        if (fDc.cur == 0 && fDc.tgt == 0) dcF.reset();
        for (double* v : { &vuE, &ll, &rr, &lr, &inPk, &outPk, &wPk, &el, &er, &em, &ec, &dcEst }) if (std::abs (*v) < 1.0e-30) *v = 0;
        publish();
    }

    double vuDb() const { return 10.0 * std::log10 (std::max (vuE, 1.0e-12)) + 3.0103; }        // a sine reads its peak level

private:
    void update()
    {
        gIn.aim (p.trimDb + p.matchDb == 0.0 ? 1.0 : db2lin (p.trimDb + p.matchDb));
        gOut.aim ((p.mute || p.muteNow) ? 0.0 : (p.gainDb == 0.0 ? 1.0 : db2lin (p.gainDb)));
        gDim.aim (p.dim ? db2lin (-12.0) : 1.0);
        // polarity and swap
        { const double a = p.polL ? -1.0 : 1.0, b = p.polR ? -1.0 : 1.0; if (p.swap) pre.aim (0, b, a, 0); else pre.aim (a, 0, 0, b); }
        // width, then mono, then pan
        {
            {   tw::Settings b = p.bands; b.scale = clampd (p.width, 0.0, 2.0); tree.set (b); fTree.aim (b.on && ! tree.passes()); }
            const double w = p.bands.on ? 1.0 : clampd (p.width, 0.0, 2.0); double m[4] = { 0.5 * (1 + w), 0.5 * (1 - w), 0.5 * (1 - w), 0.5 * (1 + w) };
            if (w == 1.0) { m[0] = 1; m[1] = 0; m[2] = 0; m[3] = 1; }
            if (p.mono) { const double a = 0.5 * (m[0] + m[2]), b = 0.5 * (m[1] + m[3]); m[0] = a; m[1] = b; m[2] = a; m[3] = b; }
            const double pn = clampd (p.pan, -1.0, 1.0); double q[4] = { 1, 0, 0, 1 };
            if (pn != 0.0)
            {
                const double t = std::abs (pn) * kPi / 2, c = std::cos (t), s = std::sin (t);
                if (p.panMode == 0) { if (pn > 0) q[0] = c; else q[3] = c; }
                else if (pn > 0) { q[0] = c; q[2] = s; }        // right: the left side's sound moves over
                else             { q[3] = c; q[1] = s; }
            }
            post.aim (q[0] * m[0] + q[1] * m[2], q[0] * m[1] + q[1] * m[3], q[2] * m[0] + q[3] * m[2], q[2] * m[1] + q[3] * m[3]);
        }
        // monitor: what you hear, on both speakers
        switch (p.monitor) { case 1: mon.aim (1, 0, 1, 0); break; case 2: mon.aim (0, 1, 0, 1); break; case 3: mon.aim (0.5, 0.5, 0.5, 0.5); break;
                             case 4: mon.aim (0.5, -0.5, 0.5, -0.5); break; default: mon.aim (1, 0, 0, 1); }
        fDc.aim (p.dc); if (first) dcF.dcBlock (sr, 1.0);
        const bool lowOn = p.lowCutHz > 0, highOn = p.highCutHz > 0;
        if (lowOn && p.lowCutHz != lastLow) { lastLow = p.lowCutHz; lc.highpass (sr, lastLow); }
        if (highOn && p.highCutHz != lastHigh) { lastHigh = p.highCutHz; hc.lowpass (sr, lastHigh); }
        fLow.aim (lowOn); fHigh.aim (highOn);
        if ((p.bassOn || p.hearLows) && p.bassHz != lastBassHz)
        { lastBassHz = p.bassHz; lp1.lowpass (sr, lastBassHz); lp2.lowpass (sr, lastBassHz); hp1.highpass (sr, lastBassHz); hp2.highpass (sr, lastBassHz); sHp1.highpass (sr, lastBassHz); sHp2.highpass (sr, lastBassHz); lastDepth = 1e9; }
        if ((p.bassOn || p.hearLows) && p.bassDepthDb != lastDepth) { lastDepth = p.bassDepthDb; sShelf.lowShelf (sr, lastBassHz, lastDepth); }
        fBass.aim (p.bassOn); fHear.aim (p.hearLows); bassMode = p.bassMode; if (p.bassOn || p.hearLows) bassLive = true;
        const int d = std::max (0, std::min (p.delaySamples, dmask - 8));
        if (d != delayCur)
        {
            if (delayCur == 0 && delayFrom == 0 && xf == 0) { std::fill (dl[0].begin(), dl[0].end(), 0.0); std::fill (dl[1].begin(), dl[1].end(), 0.0); }   // the line was not being written: what it holds is old
            if (first) { delayCur = delayFrom = d; } else { delayFrom = (xf > 0 ? delayFrom : delayCur); delayCur = d; xf = xfLen; }
        }
        if (first) { pre.snap(); post.snap(); mon.snap(); gIn.cur = gIn.tgt; gIn.left = 0; gOut.cur = gOut.tgt; gOut.left = 0; gDim.cur = gDim.tgt; gDim.left = 0;
                     fDc.cur = fDc.tgt; fLow.cur = fLow.tgt; fHigh.cur = fHigh.tgt; fBass.cur = fBass.tgt; fHear.cur = fHear.tgt; fTree.cur = fTree.tgt; first = false; }
    }
    void publish()
    {
        { bool ok = false; const double d = stagePk.change (ok); meters.peakDb.store ((float) d); meters.peakOk.store (ok); }
        auto db = [] (double v) { return v > 1.0e-6 ? (float) (20.0 * std::log10 (v)) : -120.0f; };
        meters.tpInDb.store (measureIn && tpIn.any() ? db (tpIn.peak()) : -120.0f); meters.tpOutDb.store (measureOut && tpOut.any() ? db (tpOut.peak()) : -120.0f);
        meters.inPeak.store ((float) inPk); meters.outPeak.store ((float) outPk);
        meters.weighPeakDb.store ((float) lin2db (wPk)); meters.weighVuDb.store ((float) vuDb()); meters.weighLufs.store (loudWeigh.shortTerm.load());
        meters.outL.store ((float) (10.0 * std::log10 (std::max (ll, 1.0e-12)))); meters.outR.store ((float) (10.0 * std::log10 (std::max (rr, 1.0e-12))));
        meters.corr.store (ll * rr > 1.0e-20 ? (float) clampd (lr / std::sqrt (ll * rr), -1.0, 1.0) : 0.0f);
        meters.inLufs.store (loudIn.shortTerm.load()); meters.outLufs.store (loudOut.shortTerm.load()); meters.dcOffset.store ((float) dcEst);
        for (int k = 0; k < tw::kBands; ++k) { const bool on = fTree.running(); meters.bandHeld[k].store (on ? (float) tree.heldBack (k) : 0.0f); meters.bandAgree[k].store (on ? (float) tree.agreement (k) : 1.0f); }
    }

    double sr = 48000; bool first = true, bassLive = false; int bassMode = 0;
    Matrix pre, post, mon; Gain gIn, gOut, gDim; Fade fBass, fLow, fHigh, fDc, fHear, fTree; tw::Engine tree; nd::PeakChange stagePk; nd::PeakWindow tpIn, tpOut;
    Biquad dcF, lc, hc, lp1, lp2, hp1, hp2, sHp1, sHp2, sShelf; double lastBassHz = -1, lastLow = -1, lastHigh = -1, lastDepth = 1e9;
    std::vector<double> dl[2]; int dmask = 0, dw = 0, delayCur = 0, delayFrom = 0, xf = 0, xfLen = 960;
    Loudness loudWeigh, loudIn, loudOut;
    double vuA = 0, vuE = 0, corrA = 0, ll = 0, rr = 0, lr = 0, pkFall = 0, inPk = 0, outPk = 0, wPk = 0, envA = 0, el = 0, er = 0, em = 0, ec = 0, sgn = 1, sgnTgt = 1, sgnStep = 0, bassG = 1, dcA = 0, dcEst = 0;
};
}
