#pragma once
// WAVER's engine: chorus, hyper / dimension, flanger, phaser and tremolo / auto-pan, with LOW GUARD, MONO GUARD,
// PEAK GUARD and DUCK ON HITS. JUCE-free (tests and measurement programs use it on its own) and zero latency.
//
// The signal path for each sample:
//   input -> (LOW GUARD) the effect hears only what is above lowHz; the lows go round it untouched
//         -> the effect's wet sound, mixed with the dry by MIX (DIMENSION and HYPER have their own mixes)
//         -> (MONO GUARD) the wet sound's side is turned down if the result would lose more than the limit in mono
//         -> (DUCK ON HITS) the wet sound steps back while a hit passes
//         -> (PEAK GUARD) everything down together if the peaks would rise above the input's
// MIX 0 (and every mix at 0 on HYPER / DIM) gives the input back sample for sample.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace waver
{
constexpr double kPi = 3.14159265358979323846;
enum Type { Chorus = 0, HyperDim, Flanger, Phaser, TremPan, kTypes };
enum ToneMode { ToneLpf = 0, ToneHpf };
enum LfoShape { LfoSine = 0, LfoTriangle, LfoRandom, LfoSmoothRandom };
enum TremShape { TremSine = 0, TremTriangle, TremSquare, TremSaw };
enum TremMode { Tremolo = 0, AutoPan, TremBoth };
constexpr int kClassic = 4;      // CHORUS / FLANGER / PHASER style 4: the classic sound, measured sample by sample (the default)

// tempo divisions for RATE when it follows the song, in quarter notes, longest first
constexpr int kDivs = 11;
inline double divQuarters (int i) { static const double q[kDivs] = { 16, 8, 4, 2, 1.5, 1, 0.75, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25 }; return q[std::clamp (i, 0, kDivs - 1)]; }
inline const char* divName (int i) { static const char* n[kDivs] = { "4 BARS", "2 BARS", "1 BAR", "1/2 BAR", "1/4.", "1/4", "1/8.", "1/4T", "1/8", "1/8T", "1/16" }; return n[std::clamp (i, 0, kDivs - 1)]; }

// one effect slot's settings
struct Fx
{
    int type = Chorus, style = kClassic;
    double rateHz = 0.5; bool sync = true; int div = 3; double lfoStart = 0; int lfoShape = LfoTriangle;   // lfoStart 0..1 of a cycle
    double depth = 0.42, width = 0.8, mix = 0.35;                                                        // 0..1
    // CHORUS
    int voices = 4; double delayMs = 5, spreadMs = 0, chFeedback = 0, toneHz = 20000; int toneMode = ToneLpf;
    // HYPER / DIMENSION (HYPER: RATE, DETUNE = depth, its own MIX; DIMENSION: SIZE and its own MIX)
    bool hyperOn = true, dimOn = true; int unison = 7; double hyperMix = 0.6, size = 0.55, dimMix = 0.4, hyperWidth = 0.8;
    // FLANGER
    double flDelayMs = 0.1417, flFeedback = 0.0; bool flInvert = false;
    // PHASER
    double phFreq = 600, phFeedback = 0.0, stageSpread = 0; int stages = 8;
    // TREM / PAN
    int tremMode = AutoPan, tremShape = TremSine; double smooth = 0.3;
};

// everything: two effect slots (the second one after the first, when it is on) and the guards around both
struct Settings
{
    Fx a, b; bool bOn = false;
    bool lowGuard = true; double lowHz = 150; bool monoGuard = true; double monoLimitDb = 1.5; bool peakGuard = true;
    bool duck = false; double duckAmount = 0.5, duckReturnMs = 80;
};

struct Transport { bool has = false, playing = false; double ppq = 0, bpm = 120; };

// ---------------------------------------------------------------------------------------------------------------- parts
class Delay
{
public:
    void prepare (int maxSamples) { size = 1; while (size < maxSamples + 8) size <<= 1; mask = size - 1; buf.assign ((size_t) size, 0.0f); w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    // the sample d samples before the last one pushed (d >= 1; four-point Hermite in between)
    float read (double d) const
    {
        d = std::clamp (d, 1.0, (double) size - 4.0);
        const double p = (double) (w - 1) - d; const int i = (int) std::floor (p); const float f = (float) (p - i);
        const float xm = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)], x1 = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
private:
    std::vector<float> buf; int size = 1, mask = 0, w = 0;
};

struct Biquad      // transposed direct form II, double state
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void lowpass (double sr, double f, double q) { set (sr, f, q, false); }
    void highpass (double sr, double f, double q) { set (sr, f, q, true); }
private:
    void set (double sr, double f, double q, bool hp)
    {
        const double w = 2 * kPi * std::clamp (f, 5.0, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        if (hp) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; } else { b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; }
        a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
};

// a value that glides to its target over about 20 ms: in a straight line through each block
struct Glide
{
    double cur = 0, from = 0, step = 0; bool set = false;
    void start (double target, int n, double k) { if (! set) { cur = target; set = true; } from = cur; cur = cur + k * (target - cur); step = (cur - from) / std::max (1, n); }
    double at (int i) const { return from + step * (i + 1); }
    void snap (double v) { cur = from = v; step = 0; set = true; }
};

inline double shapeOf (int shape, double ph, double rnd0, double rnd1)
{   // ph 0..1 -> -1..1
    switch (shape)
    {
        case LfoTriangle: return ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph;
        case LfoRandom: return rnd0;
        case LfoSmoothRandom: { const double s = 0.5 - 0.5 * std::cos (kPi * ph); return rnd0 + (rnd1 - rnd0) * s; }
        default: return std::sin (2 * kPi * ph);
    }
}


// ---------------------------------------------------------------------------------------------------------------- the classic sound
// Measured from reference renders at 48 kHz, one setting at a time, and checked sample by sample
// (the phaser to about -128 dB, the flanger to about -50 dB, the chorus to about -46 dB of residual).
namespace classic
{
// the MIX law: the dry part falls slowly at first (0.769 at 50 %), the wet part rises in a straight line
inline double dryOf (double m) { return 1.0 - std::pow (std::clamp (m, 0.0, 1.0), 2.115); }
inline double wetOf (double m) { return 1.0256 * std::clamp (m, 0.0, 1.0); }
// PHASER: FREQ (as the classic knob shows it, 20 Hz .. 18 kHz) -> the bottom of the sweep; measured at 20, 600 and 18000
inline double phaserBottom (double freq)
{
    const double x = std::log (std::clamp (freq, 20.0, 18000.0)), x0 = std::log (20.0), x1 = std::log (600.0), x2 = std::log (18000.0);
    const double y0 = std::log (40.0), y1 = std::log (1131.2), y2 = std::log (18604.2);
    const double l0 = (x - x1) * (x - x2) / ((x0 - x1) * (x0 - x2)), l1 = (x - x0) * (x - x2) / ((x1 - x0) * (x1 - x2)), l2 = (x - x0) * (x - x1) / ((x2 - x0) * (x2 - x1));
    return std::exp (y0 * l0 + y1 * l1 + y2 * l2);
}
// the flanger's and the chorus's taps reach the output through short fixed filters (48 kHz taps; at 50 % MIX for the flanger,
// per tap at 100 % MIX for the chorus); they are scaled here so that wetOf (mix) gives the measured level
constexpr int kFlTaps = 13, kChTaps = 10;
inline const double* flangerKernel() { static const double k[kFlTaps] = { 0.0, 0.1368, 0.3221, 0.1335, -0.0226, -0.0514, -0.0211, 0.0037, 0.0082, 0.0033, -0.0006, -0.0013, -0.0005 }; return k; }
inline const double* chorusKernel()  { static const double k[kChTaps] = { 0.0, 0.4557, 0.1408, -0.1170, 0.0393, -0.0054, -0.0018, 0.0015, -0.0005, 0.0001 }; return k; }
// a 48 kHz kernel for another sample rate: read at the same times (linear in between), same sum
inline std::vector<double> atRate (const double* k, int n, double sr, double scale)
{
    const double step = 48000.0 / sr; const int m = std::max (1, (int) std::ceil ((n - 1) / step) + 1);
    std::vector<double> out ((size_t) m, 0.0); double sum = 0, want = 0;
    for (int i = 0; i < n; ++i) want += k[i];
    for (int j = 0; j < m; ++j) { const double p = j * step; const int i = (int) p; const double f = p - i; out[(size_t) j] = i + 1 < n ? k[i] * (1 - f) + k[i + 1] * f : (i < n ? k[i] * (1 - f) : 0.0); sum += out[(size_t) j]; }
    for (auto& v : out) v *= (sum != 0 ? want / sum : 1.0) * scale;
    return out;
}
constexpr double kMinDelayMs = 0.1417;   // the flanger's and the chorus's shortest delay
constexpr double kFlSmoothMs = 21.26, kChSmoothMs = 20.0;   // how slowly the delay follows the LFO
}

// ---------------------------------------------------------------------------------------------------------------- engine
// ---------------------------------------------------------------------------------------------------------------- one effect slot
class Unit
{
public:
    static constexpr int kMaxVoices = 8, kMaxUnison = 7, kMaxStages = 24;
    struct Meters { std::atomic<float> lfoL { 0 }, lfoR { 0 }, phase { 0 }, sweepL { 0 }, sweepR { 0 }; } meters;      // the LFO now; PHASER: notch Hz, FLANGER / CHORUS: delay ms

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int maxD = (int) (sr * 0.12) + 16;          // 120 ms: every delay any type can reach
        for (auto* d4 : { &dl, &dh, &dd, &df }) for (auto& d : *d4) d.prepare (maxD);
        flK = classic::atRate (classic::flangerKernel(), classic::kFlTaps, sr, 1.0 / 0.5128);
        chK = classic::atRate (classic::chorusKernel(), classic::kChTaps, sr, 1.0 / 1.0256);
        reset();
    }
    void reset()
    {
        for (auto* d4 : { &dl, &dh, &dd, &df }) for (auto& d : *d4) d.clear();
        for (auto& b : tone) b.reset();
        for (auto& c : ap) for (auto& z : c) z = 0;
        fbL = fbR = 0; phFbL = phFbR = 0; tapeLp[0] = tapeLp[1] = 0; flFb[0] = flFb[1] = 0; dimPh[0] = 0; dimPh[1] = 0.4;
        free = 0; wow = wowT = 0; tremG[0] = tremG[1] = 1;
        for (auto& c : cTap) c.fill (0.0); for (auto& v : cSm) v = -1; cPrev[0] = cPrev[1] = 0; cPrevA[0] = cPrevA[1] = cPrevB[0] = cPrevB[1] = 0; cPos = 0;
        for (int k = 0; k < kKeys; ++k) { lastP[k] = 0; r0[k] = r1[k] = 0; }
        for (auto* g : { &gDepth, &gWidth, &gMix, &gDelay, &gSpread, &gChFb, &gFlDelay, &gFlFb, &gPhFreq, &gPhFb, &gSpreadSt, &gHyperMix, &gSize, &gDimMix, &gHyperW }) g->set = false;
    }
    void setSettings (const Fx& s) { set = s; }

    // once a block: the glides, the tone filter and where the LFO is
    void begin (int n, const Transport& tp)
    {
        const double k = 1.0 - std::exp (-n / (0.02 * sr));
        gDepth.start (set.depth, n, k); gWidth.start (set.width, n, k); gMix.start (set.mix, n, k);
        gDelay.start (set.delayMs, n, k); gSpread.start (set.spreadMs, n, k); gChFb.start (set.chFeedback, n, k);
        gFlDelay.start (set.flDelayMs, n, k); gFlFb.start (set.flFeedback, n, k); gPhFreq.start (std::log (std::max (20.0, set.phFreq)), n, k);
        gPhFb.start (set.phFeedback, n, k); gSpreadSt.start (set.stageSpread, n, k);
        gHyperMix.start (set.hyperOn ? set.hyperMix : 0.0, n, k); gSize.start (set.size, n, k); gDimMix.start (set.dimOn ? set.dimMix : 0.0, n, k);
        gHyperW.start (set.hyperWidth, n, k);
        for (auto& b : tone) { if (set.toneMode == ToneHpf) b.highpass (sr, set.toneHz, 0.7071); else b.lowpass (sr, set.toneHz, 0.7071); }
        // the LFO: locked to the song while it plays and RATE follows it; otherwise free
        const double bpm = tp.bpm > 20 ? tp.bpm : 120.0, cycQ = divQuarters (set.div);
        inc = set.sync ? bpm / 60.0 / cycQ / sr : std::clamp (set.rateHz, 0.01, 40.0) / sr;
        if (set.sync && tp.has && tp.playing) { const double c = tp.ppq / cycQ + set.lfoStart; ph0 = c - std::floor (c); }
        else ph0 = free;
        free = ph0 + inc * n; free -= std::floor (free);
        tSmooth = 1.0 - std::exp (-1.0 / (sr * (0.0005 + 0.02 * set.smooth)));
        perMs = sr * 0.001;
    }
    // one sample: x in, the slot's result (dry and wet by its mix) out
    void run (int i, double xL, double xR, double& eL, double& eR)
    {
        double ph = ph0 + inc * i; ph -= std::floor (ph);
        const double depth = gDepth.at (i), width = gWidth.at (i), mix = gMix.at (i);
        double wL = xL, wR = xR, m = mix;
        switch (set.type)
        {
            case Chorus:   if (set.style == kClassic) { classicChorus (xL, xR, ph, depth, width, mix, i, wL, wR); m = 1.0; } else chorus (xL, xR, ph, depth, width, perMs, i, wL, wR); break;
            case HyperDim: { double hL, hR; hyper (xL, xR, ph, depth, perMs, i, hL, hR); const double hm = gHyperMix.at (i);
                             const double yL = xL + hm * (hL - xL), yR = xR + hm * (hR - xR); double dL, dR; dimension (yL, yR, perMs, i, dL, dR);
                             const double dm = gDimMix.at (i); wL = yL + dm * (dL - yL); wR = yR + dm * (dR - yR); m = 1.0; } break;
            case Flanger:  if (set.style == kClassic) { classicFlanger (xL, xR, ph, depth, width, mix, i, wL, wR); m = 1.0; } else flanger (xL, xR, ph, depth, width, perMs, i, wL, wR); break;
            case Phaser:   if (set.style == kClassic) { classicPhaser (xL, xR, ph, depth, width, mix, i, wL, wR); m = 1.0; } else phaser (xL, xR, ph, depth, width, i, wL, wR); break;
            default:       trem (xL, xR, ph, depth, width, tSmooth, wL, wR); break;
        }
        eL = xL + m * (wL - xL); eR = xR + m * (wR - xR);
    }
    void end()
    {
        meters.phase.store ((float) free, std::memory_order_relaxed);
        meters.lfoL.store ((float) lastLfoL, std::memory_order_relaxed); meters.lfoR.store ((float) lastLfoR, std::memory_order_relaxed);
        meters.sweepL.store ((float) sweepL, std::memory_order_relaxed); meters.sweepR.store ((float) sweepR, std::memory_order_relaxed);
    }

private:
    static constexpr int kKeys = 10;
    double noise() { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 8388608.0 - 1.0; }
    // the LFO for one voice or side (key): the random shapes take a new value each time that key's cycle begins, so every voice wanders on its own
    double lfoK (int key, double p)
    {
        p -= std::floor (p);
        const int k = std::clamp (key, 0, kKeys - 1);
        if (set.lfoShape == LfoRandom || set.lfoShape == LfoSmoothRandom) { if (p < lastP[k]) { r0[k] = r1[k]; r1[k] = noise(); } lastP[k] = p; }
        return shapeOf (set.lfoShape, p, r0[k], r1[k]);
    }

    // CHORUS: up to 8 voices, alternately left and right, each a delay that the LFO moves; WIDTH pans them apart
    void chorus (double xL, double xR, double ph, double depth, double width, double ms, int i, double& wL, double& wR)
    {
        const int N = std::clamp (set.voices, 1, kMaxVoices);
        const double base = gDelay.at (i), spread = gSpread.at (i), fb = gChFb.at (i);
        dl[0].push ((float) (xL + fb * fbL)); dl[1].push ((float) (xR + fb * fbR));
        // the style: ENSEMBLE a second, faster wobble; TAPE a slow random wow; ANALOG a triangle and a duller sound; CLEAN a plain sine
        if (set.style == 1) { wowT += 0.00002 * (noise() - wowT * 0.2); wow += 0.0005 * (wowT - wow); }
        const double modMs = depth * 4.0 * (set.style == 1 ? 0.8 : 1.0);
        double sL = 0, sR = 0, pw = 0;
        for (int v = 0; v < N; ++v)
        {
            const double p = ph + (double) v / N;
            double l = set.style == 2 ? shapeOf (LfoTriangle, p - std::floor (p), 0, 0) : lfoK (v, p);
            if (set.style == 0) l = 0.8 * l + 0.2 * std::sin (2 * kPi * 6.7 * p);
            if (set.style == 1) l = 0.7 * l + 3.0 * wow;
            const double dMs = std::max (0.6, base + (N > 1 ? spread * v / (N - 1) : 0.0) + modMs * l);
            const int side = N > 1 ? (v & 1) : 2;
            const double tap = side == 1 ? dl[1].read (dMs * ms) : side == 0 ? dl[0].read (dMs * ms) : 0.5 * (dl[0].read (dMs * ms) + dl[1].read (dMs * ms));
            const double pos = side == 2 ? 0.0 : (side == 0 ? -width : width);
            sL += tap * 0.5 * (1 - pos); sR += tap * 0.5 * (1 + pos); pw += 0.25 * (1 - pos) * (1 - pos);
            if (v == 0) { sweepL = dMs; if (i == 0) lastLfoL = l; } if (v == 1) { sweepR = dMs; if (i == 0) lastLfoR = l; }
        }
        const double g = 0.9 / std::sqrt (std::max (1e-6, pw));      // (the voices at about the input's level, each side)
        sL *= g; sR *= g;
        if (set.style == 2) { sL = std::tanh (sL * 1.2) / 1.2; sR = std::tanh (sR * 1.2) / 1.2; }
        fbL = sL; fbR = sR;
        wL = tone[0].run (sL); wR = tone[1].run (sR);
        if (set.style == 2) { const double a = 1.0 - std::exp (-2 * kPi * 7000.0 / sr); tapeLp[0] += a * (wL - tapeLp[0]); tapeLp[1] += a * (wR - tapeLp[1]); wL = tapeLp[0]; wR = tapeLp[1]; }
    }

    // HYPER: up to 7 unison voices, each its own slightly different slow drift (DETUNE), spread across the stereo field
    void hyper (double xL, double xR, double ph, double detune, double ms, int i, double& hL, double& hR)
    {
        const int U = std::clamp (set.unison, 1, kMaxUnison);
        const double hw = gHyperW.at (i);
        dh[0].push ((float) xL); dh[1].push ((float) xR);
        double sL = 0, sR = 0;
        for (int v = 0; v < U; ++v)
        {
            const double s = U > 1 ? 2.0 * v / (U - 1) - 1.0 : 0.0;                 // -1 .. 1 across the field
            const double r = 0.55 + 0.9 * std::fmod (v * 0.618034, 1.0);           // each voice its own speed
            const double p = ph * r + v * 0.37;
            const double dMs = 7.0 + 2.3 * v + detune * 4.5 * (0.4 + 0.6 * std::abs (s)) * std::sin (2 * kPi * p);
            const double tap = s < -0.01 ? dh[0].read (dMs * ms) : s > 0.01 ? dh[1].read (dMs * ms) : 0.5 * (dh[0].read (dMs * ms) + dh[1].read (dMs * ms));
            const double pos = s * hw;
            sL += tap * (1 - pos); sR += tap * (1 + pos);
            if (v == 0 && i == 0) lastLfoL = std::sin (2 * kPi * p);
            if (v == U - 1 && i == 0) lastLfoR = std::sin (2 * kPi * p);
        }
        const double g = 1.0 / std::sqrt ((double) U) * 0.75;
        hL = tone[0].run (sL * g); hR = tone[1].run (sR * g);
    }

    // DIMENSION: four short delays, two of them out of phase, crossed between the sides; SIZE sets how long and how much they move
    void dimension (double yL, double yR, double ms, int i, double& dL, double& dR)
    {
        const double sz = gSize.at (i), s = 0.3 + 1.7 * sz;
        dd[0].push ((float) yL); dd[1].push ((float) yR);
        dimPh[0] += 0.23 / sr; dimPh[1] += 0.31 / sr; for (auto& p : dimPh) p -= std::floor (p);
        const double a = shapeOf (LfoTriangle, dimPh[0], 0, 0), b = shapeOf (LfoTriangle, dimPh[1], 0, 0);
        const double m = 0.5 + 1.5 * sz;
        const double t1 = dd[0].read ((s * 7.0 + m * a) * ms), t2 = dd[1].read ((s * 7.0 - m * a) * ms);
        const double t3 = dd[0].read ((s * 13.0 + m * b) * ms), t4 = dd[1].read ((s * 13.0 - m * b) * ms);
        dL = 0.6 * yL + 0.55 * t1 - 0.4 * t4; dR = 0.6 * yR + 0.55 * t2 - 0.4 * t3;
        (void) i;
    }

    // FLANGER: one short delay each side that the LFO sweeps (WIDTH: the sides apart by up to half a cycle); FEEDBACK + or -
    void flanger (double xL, double xR, double ph, double depth, double width, double ms, int i, double& wL, double& wR)
    {
        const double base = std::max (0.1, gFlDelay.at (i)), fb = std::clamp (gFlFb.at (i), -0.97, 0.97);
        const bool tz = set.style == 2, tape = set.style == 0;
        const double x[2] = { xL, xR }; double out[2];
        for (int c = 0; c < 2; ++c)
        {
            const double l = lfoK (c, ph + (c ? 0.5 * width : 0.0));
            const double sweep = 0.5 + 0.5 * l;
            const double dMs = tz ? base * sweep * depth + base * (1 - depth) * 0.5 : base * (1.0 - 0.95 * depth * sweep);
            double in = x[c] + fb * flFb[c];
            if (tape) { const double a = 1.0 - std::exp (-2 * kPi * 6000.0 / sr); tapeLp[c] += a * (in - tapeLp[c]); in = std::tanh (tapeLp[c]); }
            else if (set.style == 1) in = std::tanh (in);
            df[(size_t) c].push ((float) in);
            const double tap = df[(size_t) c].read (std::max (0.02, dMs) * ms) * (set.flInvert ? -1.0 : 1.0);
            flFb[c] = tap;
            const double ref = tz ? df[(size_t) c].read (base * 0.5 * ms) : x[c];
            out[c] = 0.5 * (ref + tap);
            if (c == 0) { sweepL = dMs; if (i == 0) lastLfoL = l; } else { sweepR = dMs; if (i == 0) lastLfoR = l; }
        }
        wL = tone[0].run (out[0]); wR = tone[1].run (out[1]);
    }

    // PHASER: a chain of all-pass stages each side; FREQ is the middle of the sweep, DEPTH up to three octaves either way
    void phaser (double xL, double xR, double ph, double depth, double width, int i, double& wL, double& wR)
    {
        const int S = std::clamp (set.stages & ~1, 2, 12);
        const double logF = gPhFreq.at (i), fb = gPhFb.at (i) * (set.style == 2 ? -1.0 : 1.0), spr = gSpreadSt.at (i) + (set.style == 3 ? 0.5 : 0.0);
        const double x[2] = { xL, xR }; double out[2];
        for (int c = 0; c < 2; ++c)
        {
            const double l = lfoK (c, ph + (c ? 0.5 * width : 0.0));
            const double fc = std::clamp (std::exp (logF) * std::pow (2.0, 3.0 * depth * l), 20.0, sr * 0.42);
            double y = x[c] + fb * (c ? phFbR : phFbL);
            if (set.style == 0) y = std::tanh (y);
            for (int s = 0; s < S; ++s)
            {
                double f = fc;
                if (spr > 1e-4) { const double off = (s - (S - 1) * 0.5) * 0.35 * spr; f = std::clamp (fc * std::pow (2.0, set.style == 3 && (s & 1) ? -off : off), 20.0, sr * 0.42); }
                const double t = std::tan (kPi * f / sr), a = (t - 1) / (t + 1);
                const double o = a * y + ap[(size_t) c][(size_t) s]; ap[(size_t) c][(size_t) s] = y - a * o; y = o;
            }
            (c ? phFbR : phFbL) = y;
            out[c] = 0.5 * (x[c] + y);
            if (c == 0) { sweepL = fc; if (i == 0) lastLfoL = l; } else { sweepR = fc; if (i == 0) lastLfoR = l; }
        }
        wL = out[0]; wR = out[1];
    }


    // ---- the classic sound (style kClassic) ----
    // PHASER: POLES = STAGES / 2; each pole two identical first-order all-passes (coefficient from pi f / sr, no warping),
    // the stage frequency moving in a straight line in Hz from the bottom (FREQ) to bottom * (1 + 8 pi DEPTH^3); STAGE SPREAD
    // moves the poles apart by octaves (+1, +2, .. then .., -2, -1, times SPREAD); FEEDBACK from the chain's end, 0.99 at 100 %
    void classicPhaser (double xL, double xR, double ph, double depth, double width, double mix, int i, double& wL, double& wR)
    {
        const int P = std::clamp (set.stages / 2, 1, kMaxStages / 2);
        const double lo = classic::phaserBottom (std::exp (gPhFreq.at (i))), hi = lo * (1.0 + 8.0 * kPi * depth * depth * depth);
        const double fb = 0.99 * std::clamp (gPhFb.at (i), -1.0, 1.0), m2 = std::pow (2.0, std::clamp (gSpreadSt.at (i), 0.0, 1.0));
        const double dry = classic::dryOf (mix), wet = classic::wetOf (mix);
        const double x[2] = { xL, xR }; double out[2];
        for (int c = 0; c < 2; ++c)
        {
            const double l = lfoK (c, ph + (c ? 0.5 * width : 0.0)), fc = lo + (hi - lo) * (0.5 + 0.5 * l);
            double y = x[c] + fb * (c ? phFbR : phFbL);
            for (int k = 0; k < P; ++k)
            {
                const int half = P / 2;
                const int j = k < half ? k + 1 : (P % 2 == 1 && k == half) ? 0 : -(P - k);      // (4 poles: +1 +2 -2 -1 octaves)
                const double t = kPi * fc * std::pow (m2, j) / sr, a = (t - 1) / (t + 1);
                for (int s = 2 * k; s < 2 * k + 2; ++s) { const double o = a * y + ap[(size_t) c][(size_t) s]; ap[(size_t) c][(size_t) s] = y - a * o; y = o; }
            }
            (c ? phFbR : phFbL) = y;
            out[c] = dry * x[c] + wet * y;
            if (c == 0) { sweepL = fc; if (i == 0) lastLfoL = l; } else { sweepR = fc; if (i == 0) lastLfoR = l; }
        }
        wL = out[0]; wR = out[1];
    }

    // FLANGER: one delay each side, from the shortest delay (DELAY) up by 3.5 ms * DEPTH, the delay following the LFO through a
    // 21 ms smoothing; the line takes the input plus FEEDBACK (0.99 at 100 %) times the tap, read 2 samples (at 48 kHz) shorter;
    // the tap reaches the output through a short fixed filter
    void classicFlanger (double xL, double xR, double ph, double depth, double width, double mix, int i, double& wL, double& wR)
    {
        const double lo = std::max (0.05, gFlDelay.at (i)), span = 3.5 * depth, fb = 0.99 * std::clamp (gFlFb.at (i), -1.0, 1.0) * (set.flInvert ? -1.0 : 1.0);
        const double a = std::exp (-1.0 / (classic::kFlSmoothMs * 0.001 * sr)), off = 2.0 * sr / 48000.0;
        const double dry = classic::dryOf (mix), wet = classic::wetOf (mix);
        const double x[2] = { xL, xR }; double out[2];
        const int nk = (int) flK.size();
        for (int c = 0; c < 2; ++c)
        {
            const double l = lfoK (c, ph + (c ? 0.5 * width : 0.0));
            const double d = (lo + span * (0.5 + 0.5 * l)) * sr * 0.001;
            cSm[c] = cSm[c] < 0 ? d : a * cSm[c] + (1 - a) * d;
            df[(size_t) c].push ((float) (x[c] + fb * cPrev[c]));
            const double tap = df[(size_t) c].read (std::max (1.0, cSm[c] - off));
            cPrev[c] = tap; cTap[(size_t) c][(size_t) (cPos & 63)] = tap;
            double w = 0; for (int j = 0; j < nk; ++j) w += flK[(size_t) j] * cTap[(size_t) c][(size_t) ((cPos - j) & 63)];
            out[c] = dry * x[c] + wet * w;
            if (c == 0) { sweepL = cSm[c] / (sr * 0.001); if (i == 0) lastLfoL = l; } else { sweepR = cSm[c] / (sr * 0.001); if (i == 0) lastLfoR = l; }
        }
        ++cPos;
        wL = out[0]; wR = out[1];
    }

    // CHORUS: two taps each side, each on its own line with its own FEEDBACK loop (0.99 at 100 %), at the shortest delay + SPREAD (the second delay) and + DELAY (the first), moving in
    // opposite directions over 62.5 ms * DEPTH^2, each delay following the LFO through a 20 ms smoothing, the right side
    // WIDTH * half a cycle on; the taps reach the output through a short fixed filter, then TONE (above 19.9 kHz: off)
    void classicChorus (double xL, double xR, double ph, double depth, double width, double mix, int i, double& wL, double& wR)
    {
        const double span = 62.5 * depth * depth, dA = classic::kMinDelayMs + std::max (0.0, gSpread.at (i)), dB = classic::kMinDelayMs + std::max (0.0, gDelay.at (i));
        const double fb = 0.99 * std::clamp (gChFb.at (i), 0.0, 1.0), a = std::exp (-1.0 / (classic::kChSmoothMs * 0.001 * sr)), off = 2.0 * sr / 48000.0;
        const double dry = classic::dryOf (mix), wet = classic::wetOf (mix);
        const double x[2] = { xL, xR }; double out[2];
        const int nk = (int) chK.size();
        for (int c = 0; c < 2; ++c)
        {
            const double l = lfoK (c, ph + (c ? 0.5 * width : 0.0)), u = 0.5 + 0.5 * l;
            const double t0 = (dA + span * u) * sr * 0.001, t1 = (dB + span * (1.0 - u)) * sr * 0.001;
            double& s0 = cSm[2 + 2 * c]; double& s1 = cSm[3 + 2 * c];
            s0 = s0 < 0 ? t0 : a * s0 + (1 - a) * t0; s1 = s1 < 0 ? t1 : a * s1 + (1 - a) * t1;
            dl[(size_t) c].push ((float) (x[c] + fb * cPrevA[c])); dh[(size_t) c].push ((float) (x[c] + fb * cPrevB[c]));      // each tap its own line and loop
            cPrevA[c] = dl[(size_t) c].read (std::max (1.0, s0 - off)); cPrevB[c] = dh[(size_t) c].read (std::max (1.0, s1 - off));
            const double sum = cPrevA[c] + cPrevB[c]; cTap[(size_t) c][(size_t) (cPos & 63)] = sum;
            double w = 0; for (int j = 0; j < nk; ++j) w += chK[(size_t) j] * cTap[(size_t) c][(size_t) ((cPos - j) & 63)];
            if (set.toneHz < 19900) w = tone[(size_t) c].run (w);
            out[c] = dry * x[c] + wet * w;
            if (c == 0) { sweepL = s0 / (sr * 0.001); if (i == 0) lastLfoL = l; } else { sweepR = s0 / (sr * 0.001); if (i == 0) lastLfoR = l; }
        }
        ++cPos;
        wL = out[0]; wR = out[1];
    }

    // TREM / PAN: the level moves (TREMOLO), the sound moves between the sides (AUTO-PAN), or both; SMOOTH rounds the edges
    void trem (double xL, double xR, double ph, double depth, double width, double k, double& wL, double& wR)
    {
        auto shape = [&] (double p) { p -= std::floor (p); switch (set.tremShape) { case TremTriangle: return p < 0.5 ? 4 * p - 1 : 3 - 4 * p; case TremSquare: return p < 0.5 ? 1.0 : -1.0; case TremSaw: return 1 - 2 * p; default: return std::sin (2 * kPi * p); } };
        double gL = 1, gR = 1;
        if (set.tremMode == Tremolo || set.tremMode == TremBoth)
        {
            const double off = set.tremMode == Tremolo ? 0.5 * width : 0.0;
            gL *= 1 - depth * (0.5 - 0.5 * shape (ph)); gR *= 1 - depth * (0.5 - 0.5 * shape (ph + off));
        }
        if (set.tremMode == AutoPan || set.tremMode == TremBoth)
        {
            const double a = depth * width * shape (ph + (set.tremMode == TremBoth ? 0.25 : 0.0));
            gL *= std::min (1.0, 1 - a); gR *= std::min (1.0, 1 + a);
        }
        tremG[0] += k * (gL - tremG[0]); tremG[1] += k * (gR - tremG[1]);
        wL = xL * tremG[0]; wR = xR * tremG[1];
        lastLfoL = shape (ph); lastLfoR = shape (ph + 0.5 * width);
    }

    Fx set;
    double sr = 48000, ph0 = 0, inc = 0, tSmooth = 1, perMs = 48;
    std::array<Delay, 2> dl, dh, dd, df;
    std::array<Biquad, 2> tone;
    std::array<std::array<double, kMaxStages>, 2> ap {};
    double fbL = 0, fbR = 0, phFbL = 0, phFbR = 0, tapeLp[2] = { 0, 0 }, flFb[2] = { 0, 0 }, dimPh[2] = { 0, 0.4 };
    double free = 0, wow = 0, wowT = 0, tremG[2] = { 1, 1 }, sweepL = 0, sweepR = 0, lastLfoL = 0, lastLfoR = 0;
    double lastP[kKeys] {}, r0[kKeys] {}, r1[kKeys] {};
    Glide gDepth, gWidth, gMix, gDelay, gSpread, gChFb, gFlDelay, gFlFb, gPhFreq, gPhFb, gSpreadSt, gHyperMix, gSize, gDimMix, gHyperW;
    uint32_t seed = 0x2545F491u;
    std::vector<double> flK, chK;                          // the classic output filters at this sample rate
    std::array<std::array<double, 64>, 2> cTap {};         // the classic taps, newest at cPos
    double cSm[6] { -1, -1, -1, -1, -1, -1 }, cPrev[2] { 0, 0 }, cPrevA[2] { 0, 0 }, cPrevB[2] { 0, 0 }; unsigned cPos = 0;
};

// ---------------------------------------------------------------------------------------------------------------- the engine
class Engine
{
public:
    // what the window shows (written by the audio thread, read by the window)
    struct Meters
    {
        std::atomic<float> monoLossDb { 0 }, monoGuardDb { 0 };                  // what the result loses in mono beyond the input; what MONO GUARD took off the side
        std::atomic<float> corr { 1 }, peakL { 0 }, peakR { 0 }, guardDb { 0 }, duckDb { 0 };
    } meters;
    std::array<Unit, 2> units;

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        for (auto& u : units) u.prepare (sr);
        reset();
    }
    void reset()
    {
        for (auto& u : units) u.reset();
        for (auto& b : lowHp) for (auto& f : b) f.reset();
        eMonoIn = eStIn = eMonoOut = eStOut = 1e-12; sideG = 1; sideT = 1; extra = 0;
        pkIn = pkOut = 0; guardG = 1; envF = envS = 0; duckG = 1;
        cross = cxx = cyy = 1e-12; mPkL = mPkR = 0; gDuckAmt.set = false; bOnG = set.bOn ? 1.0 : 0.0;
    }
    void setSettings (const Settings& s) { set = s; units[0].setSettings (s.a); units[1].setSettings (s.b); }
    const Settings& settings() const { return set; }
    double sampleRate() const { return sr; }

    void process (float* L, float* R, int n, const Transport& tp)
    {
        if (n <= 0) return;
        const bool stereo = R != nullptr;
        const double k = 1.0 - std::exp (-n / (0.02 * sr));
        gDuckAmt.start (set.duck ? set.duckAmount : 0.0, n, k);
        units[0].begin (n, tp); units[1].begin (n, tp);
        if (set.lowGuard) for (auto& b : lowHp) { b[0].highpass (sr, set.lowHz, 0.5411961); b[1].highpass (sr, set.lowHz, 1.3065630); }

        const double eK = 1.0 - std::exp (-1.0 / (0.3 * sr)), pkRel = 1.0 - std::exp (-1.0 / (2.0 * sr));
        const double gAtt = 1.0 - std::exp (-1.0 / (0.005 * sr)), gRel = 1.0 - std::exp (-1.0 / (0.8 * sr));
        const double fAtt = 1.0 - std::exp (-1.0 / (0.0005 * sr)), fRel = 1.0 - std::exp (-1.0 / (0.02 * sr)), sAtt = 1.0 - std::exp (-1.0 / (0.03 * sr)), sRel = 1.0 - std::exp (-1.0 / (0.3 * sr));
        const double dAtt = 1.0 - std::exp (-1.0 / (0.001 * sr)), dRel = 1.0 - std::exp (-1.0 / (std::max (5.0, set.duckReturnMs) * 0.001 * sr));
        const double sideK = 1.0 - std::exp (-1.0 / (0.05 * sr)), mK = 1.0 - std::exp (-1.0 / (0.5 * sr)), bK = 1.0 - std::exp (-1.0 / (0.01 * sr));
        const double bTarget = set.bOn ? 1.0 : 0.0;

        for (int i = 0; i < n; ++i)
        {
            const double inL = L[i], inR = stereo ? R[i] : inL;

            // LOW GUARD: the effects hear only what is above lowHz (24 dB / octave); the rest of the input goes round them as it is,
            // so the output is input + (what the effects make of the highs - the highs): exact at MIX 0, and the lows untouched
            double xL = inL, xR = inR;
            if (set.lowGuard) { xL = lowHp[0][1].run (lowHp[0][0].run (inL)); xR = lowHp[1][1].run (lowHp[1][0].run (inR)); }
            const double lowL = inL - xL, lowR = inR - xR;

            // slot 1, then slot 2 on slot 1's result (slot 2 fades in and out over 10 ms when it is switched)
            double eL, eR; units[0].run (i, xL, xR, eL, eR);
            bOnG += bK * (bTarget - bOnG);
            if (bOnG > 1e-4) { double fL, fR; units[1].run (i, eL, eR, fL, fR); eL += bOnG * (fL - eL); eR += bOnG * (fR - eR); }
            else if (bTarget <= 0) bOnG = 0;      // (off: slot 2 does no work)

            // MONO GUARD: the added sound's side is turned down when the result loses more in mono than the input does
            if (set.monoGuard && stereo)
            {
                const double aL = eL - xL, aR = eR - xR, am = 0.5 * (aL + aR), as = 0.5 * (aL - aR) * sideG;
                eL = xL + am + as; eR = xR + am - as;
            }
            // DUCK ON HITS: the added sound steps back while a hit passes
            {
                const double a = std::max (std::abs (inL), std::abs (inR));
                envF += (a > envF ? fAtt : fRel) * (a - envF); envS += (a > envS ? sAtt : sRel) * (a - envS);      // (both follow the peaks: a steady sound gives a ratio near 1)
                const double amt = gDuckAmt.at (i);
                const double hit = envS > 1e-6 ? std::clamp ((envF / envS - 1.3) / 0.7, 0.0, 1.0) : 0.0;
                const double t = 1.0 - amt * hit;
                duckG += (t < duckG ? dAtt : dRel) * (t - duckG);
                if (amt > 0 || duckG < 1) { eL = xL + duckG * (eL - xL); eR = xR + duckG * (eR - xR); }
            }

            double oL = lowL + eL, oR = lowR + eR;

            // MONO GUARD's measure: the input's and the result's loss in mono (0.3 s); the side moves in small steps towards the limit
            if (stereo)
            {
                const double mi = 0.5 * (inL + inR), mo = 0.5 * (oL + oR);
                eMonoIn += eK * (mi * mi - eMonoIn); eStIn += eK * (0.5 * (inL * inL + inR * inR) - eStIn);
                eMonoOut += eK * (mo * mo - eMonoOut); eStOut += eK * (0.5 * (oL * oL + oR * oR) - eStOut);
                if ((++ctr & 63) == 0)
                {
                    const double lossIn = eStIn > 1e-10 ? 10 * std::log10 ((eMonoIn + 1e-14) / eStIn) : 0, lossOut = eStOut > 1e-10 ? 10 * std::log10 ((eMonoOut + 1e-14) / eStOut) : 0;
                    extra = std::max (0.0, lossIn - lossOut);
                    const double lim = set.monoLimitDb;
                    if (set.monoGuard && eStOut > 1e-8)
                    {
                        if (extra > lim) sideT = std::max (0.0, sideT - 0.012 * (extra - lim + 0.1));
                        else if (extra < 0.88 * lim) sideT = std::min (1.0, sideT + 0.0015 * (0.88 * lim - extra + 0.1));
                    }
                    else sideT = 1;
                }
                sideG += sideK * (sideT - sideG);
            }

            // PEAK GUARD: everything down together when the peaks would rise above the input's (12 dB at most)
            {
                const double pi = std::max (std::abs (inL), std::abs (inR)), po = std::max (std::abs (oL), std::abs (oR));
                pkIn = pi > pkIn ? pi : pkIn + pkRel * (pi - pkIn); pkOut = po > pkOut ? po : pkOut + pkRel * (po - pkOut);
                const double t = set.peakGuard && pkOut > 1e-6 ? std::clamp (pkIn / pkOut, 0.25, 1.0) : 1.0;
                guardG += (t < guardG ? gAtt : gRel) * (t - guardG);
                if (set.peakGuard && po * guardG > pkIn && po > 1e-9) guardG = std::max (0.25, pkIn / po);    // (a peak never gets through above the input's)
                oL *= guardG; oR *= guardG;
            }

            // the meters
            if (stereo) { cross += mK * (oL * oR - cross); cxx += mK * (oL * oL - cxx); cyy += mK * (oR * oR - cyy); }
            mPkL = std::max (mPkL * 0.99995, std::abs (oL)); mPkR = std::max (mPkR * 0.99995, std::abs (oR));

            L[i] = (float) oL; if (stereo) R[i] = (float) oR;
        }

        // the meters, once a block
        units[0].end(); units[1].end();
        meters.monoLossDb.store ((float) -extra, std::memory_order_relaxed); meters.monoGuardDb.store ((float) (20 * std::log10 (std::max (1e-3, sideG))), std::memory_order_relaxed);
        meters.corr.store ((float) (cross / std::sqrt (cxx * cyy + 1e-24)), std::memory_order_relaxed);
        meters.peakL.store ((float) mPkL, std::memory_order_relaxed); meters.peakR.store ((float) mPkR, std::memory_order_relaxed);
        meters.guardDb.store ((float) (20 * std::log10 (guardG)), std::memory_order_relaxed); meters.duckDb.store ((float) (20 * std::log10 (std::max (1e-3, duckG))), std::memory_order_relaxed);

        // a value that is not finite (it should never happen): silence this block and start again
        if (! std::isfinite (guardG) || ! std::isfinite (sideG) || ! std::isfinite ((double) L[n - 1]) || (stereo && ! std::isfinite ((double) R[n - 1])))
        { for (int i = 0; i < n; ++i) { L[i] = 0; if (stereo) R[i] = 0; } reset(); }
    }

private:
    Settings set;
    double sr = 48000;
    std::array<std::array<Biquad, 2>, 2> lowHp;
    double eMonoIn = 1e-12, eStIn = 1e-12, eMonoOut = 1e-12, eStOut = 1e-12, sideG = 1, sideT = 1, extra = 0; unsigned ctr = 0;
    double pkIn = 0, pkOut = 0, guardG = 1, envF = 0, envS = 0, duckG = 1, bOnG = 0;
    double cross = 1e-12, cxx = 1e-12, cyy = 1e-12, mPkL = 0, mPkR = 0;
    Glide gDuckAmt;
};
} // namespace waver
