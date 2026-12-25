// SPOTLIGHT: the vocal chain. Eight stages behind one knob:
// GATE > TUNE > clean-up (high-pass, de-plosive, mud, harshness) > COMP (level riding, two compressors in series, parallel compression)
// > TONE > DE-ESS > HEAT > WIDTH + SPACE (sends), then level match and a safety limiter.
// The vocal is first brought to a nominal level (kNominalDb RMS), so every threshold follows the voice: the chain behaves the same
// whatever level the track was recorded at. The gain is taken out again at the end.
#pragma once
#include "LinearSplit.h"
#include "PeakChange.h"
#include <cmath>
#include <vector>
#include <array>
#include <atomic>
#include <algorithm>
#include <juce_dsp/juce_dsp.h>
#include "LevelMatch.h"
#include "RecallDSP.h"          // RECALL's engine, unchanged (the same file as plugins/RECALL/Source/RecallDSP.h): the delay is made of its passes

namespace spot
{
static constexpr double kPi = 3.14159265358979323846;
static constexpr double kNominalDb = -20.0;
static constexpr double kSibRatio = 1.0, kSibZc = 4500.0;   // an S: the hiss band this many dB over the vowel band, and this many Hz by zero crossings
static constexpr double kResoOver = 2.5;                    // a band may stick out this many dB over its neighbours before the suppressor acts
static constexpr double kSibFcScale = 0.9;                  // zero-crossing rate to the centre of the cut
static constexpr double kSibAbove = 11.0;                   // ...or, once the singer is known: this many dB brighter than their sung notes
static constexpr double kSibTrim = 5.0;                     // once their S's are known: a typical one is asked down by this much, louder ones by more
static constexpr double kSibOver = 14.0;                    // how far under the sung level an S may sit before it is turned down (dB)                 // the level the chain works at (RMS of the sung parts)
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }
inline double lin2db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-9)); }
inline double clamp01 (double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline double coef (double seconds, double sr) { return std::exp (-1.0 / std::max (1.0e-6, seconds * sr)); }

enum Stage { Gate, Tune, DeEss, Comp, Tone, Heat, Width, Space, kStages };
enum CompModel { Fet, Opto, Vca, Mu };
enum HeatType { Tube, Tape, Grit };
enum SpaceType { PlateSp, RoomSp, HallSp, LiveRoomSp, RockRoomSp, WoodRoomSp, ChamberSp, ChapelSp, ScoringSp, kSpaces };   // from LiveRoomSp on: AZIMOTH's studios
static constexpr int kStudios = kSpaces - LiveRoomSp;
enum DelayTime { Slap, Sixteenth, Eighth, EighthDot, Quarter };

// What a preset is: the character of each stage, and how far the knob takes each stage (at 50 % and at 100 %).
struct Voice
{
    float deessHz = 6000;
    int c1 = Fet, c2 = Opto; float c1Depth = 1, c2Depth = 1;
    float hpf = 90, bodyHz = 180, bodyDb = 0, mudHz = 320, mudDb = -2, presHz = 4000, presDb = 2, airHz = 12000, airDb = 3, airAtten = 0;   // air: ALLOY's resonant shelf; airAtten: its wide cut lower down (dB)
    int heat = Tube; float heatDrive = 1;
    float dblMs = 16, dblCents = 8;
    int space = PlateSp; float revSize = 1, revPre = 30, revSend = 1, dlySend = 0, dlyFb = 0.25f; int dlyTime = Slap;
    int dlyStyle = 1; float dlyAge = 1;    // the delay's machine (RECALL's styles: 0 CLEAN, 1 STUDIO, 2 LOOP, 3 BUCKET, 4 ENSEMBLE, 5 RACK, 6 DUST, 7 DIFFUSE) and how worn it is (0..2)
    float tuneSpeed = 25;
    float ride = 0.7f;                     // level riding before the compressors (0..1)
    float reso = 0.6f;                     // resonance suppressor (0..1)
    float parallel = 0;                    // parallel compression: a hard-squeezed copy mixed in under the voice (0..1)
    float curve[kStages][2] = {};          // stage amount with the knob at 50 and at 100
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {};
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    double run (int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void hp (double sr, double f, double q = 0.7071) { const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void lp (double sr, double f, double q = 0.7071) { const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void bp (double sr, double f, double q) { const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q); set (al, 0, -al, 1 + al, -2 * c, 1 - al); }
    void bell (double sr, double f, double gDb, double q)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    // q 0.707 = a plain shelf; higher = a resonant one (ALLOY's AIR band: a small dip just below the corner, more lift above it)
    void shelf (double sr, double f, double gDb, bool high, double q = 0.7071)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * std::min (f, sr * 0.49) / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2 * q), k = 2 * std::sqrt (A) * al;
        if (high) set (A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k), (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
        else      set (A * ((A + 1) - (A - 1) * c + k), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - k), (A + 1) + (A - 1) * c + k, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - k);
    }
};

struct Ring
{
    std::vector<float> b; int w = 0, n = 1;
    void init (int len) { n = 1; while (n < len + 8) n <<= 1; b.assign ((size_t) n, 0.0f); w = 0; }
    void push (double x) { b[(size_t) w] = (float) x; w = (w + 1) & (n - 1); }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); }
    double at (double d) const { const int i = (int) d; const double f = d - i; const double a = b[(size_t) ((w - 1 - i) & (n - 1))], c = b[(size_t) ((w - 2 - i) & (n - 1))]; return a + (c - a) * f; }
    double tap (int d) const { return b[(size_t) ((w - 1 - d) & (n - 1))]; }
    // 8-point windowed sinc (the tuner reads with this: a 4-point read loses about a dB of air), d >= 4
    double sinc (double d) const
    {
        static const struct Table { float t[65][8]; Table() { for (int p = 0; p <= 64; ++p) { double sum = 0; for (int k = 0; k < 8; ++k) { const double x = (k - 3) - p / 64.0, w = 0.5 + 0.5 * std::cos (kPi * x / 4.0);
            const double v = std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x) * (std::abs (x) < 4 ? w : 0.0); t[p][k] = (float) v; sum += v; } for (auto& v : t[p]) v = (float) (v / sum); } } } table;
        const int i = (int) d; const double f = (d - i) * 64.0; const int p = (int) f; const double a = f - p;
        double y0 = 0, y1 = 0;                              // the sample at delay i - 3 + k ... i + 4: tap (i + 3 - k) pairs with offset (k - 3) - frac
        for (int k = 0; k < 8; ++k) { const double v = tap (i - 3 + k); y0 += v * table.t[p][k]; y1 += v * table.t[std::min (64, p + 1)][k]; }
        return y0 + a * (y1 - y0);
    }
    // 4-point Hermite, d = delay in samples (0 = the newest sample)
    double herm (double d) const
    {
        const int i = (int) d; const double f = d - i;
        const double xm = tap (i - 1 < 0 ? 0 : i - 1), x0 = tap (i), x1 = tap (i + 1), x2 = tap (i + 2);
        const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

struct AP
{
    Ring r; double len = 1, g = 0.5;
    void init (double l, double gain) { len = l; g = gain; r.init ((int) l + 40); }
    void clear() { r.clear(); }
    double run (double x, double mod = 0) { const double d = r.at (len + mod - 1); const double v = x + g * d; r.push (v); return d - g * v; }
};

// Dattorro's figure-eight plate (1997), as in AZIMOTH. Decay and damping can change while it runs.
struct Plate
{
    double sr = 48000, k = 1, decay = 0.5, bwA = 0, dampA = 0, bwY = 0, dL = 0, dR = 0, ph = 0;
    AP in[4], mL, mR, aL, aR; Ring dl1, dl2, dr1, dr2;
    double s (double x) const { return x * k; }
    void init (double rate)
    {
        sr = rate; k = sr / 29761.0;
        in[0].init (s (142), 0.75); in[1].init (s (107), 0.75); in[2].init (s (379), 0.625); in[3].init (s (277), 0.625);
        mL.init (s (672), -0.70); mR.init (s (908), -0.70); aL.init (s (1800), 0.5); aR.init (s (2656), 0.5);
        dl1.init ((int) s (4453)); dl2.init ((int) s (3720)); dr1.init ((int) s (4217)); dr2.init ((int) s (3163));
        tune (1.6, 9000, 6000);
    }
    void tune (double t60, double bandwidthHz, double dampHz)
    {
        const double half = (672 + 4453 + 1800 + 3720) / 29761.0;
        decay = std::pow (10.0, -3.0 * (half / 2) / t60);
        bwA = std::exp (-2 * kPi * bandwidthHz / sr); dampA = std::exp (-2 * kPi * dampHz / sr);
    }
    void clear() { for (auto* a : { &in[0], &in[1], &in[2], &in[3], &mL, &mR, &aL, &aR }) a->clear(); for (auto* r : { &dl1, &dl2, &dr1, &dr2 }) r->clear(); bwY = dL = dR = 0; }
    void run (double x, double& outL, double& outR)
    {
        bwY = x + bwA * (bwY - x);
        double v = bwY; for (auto& a : in) v = a.run (v);
        ph += 2 * kPi * 1.0 / sr; if (ph > 2000 * kPi) ph -= 2000 * kPi; const double ex = 8 * k;
        double l = v + decay * dr2.at (s (3163) - 1);
        l = mL.run (l, ex * std::sin (ph)); dl1.push (l);
        double l2 = dl1.at (s (4453) - 1); dL = l2 + dampA * (dL - l2); l2 = aL.run (dL * decay); dl2.push (l2);
        double r = v + decay * dl2.at (s (3720) - 1);
        r = mR.run (r, ex * std::cos (ph * 0.87)); dr1.push (r);
        double r2 = dr1.at (s (4217) - 1); dR = r2 + dampA * (dR - r2); r2 = aR.run (dR * decay); dr2.push (r2);
        outL = 0.6 * (dr1.at (s (266)) + dr1.at (s (2974)) - aR.r.at (s (1913)) + dr2.at (s (1996)) - dl1.at (s (1990)) - aL.r.at (s (187)) - dl2.at (s (1066)));
        outR = 0.6 * (dl1.at (s (353)) + dl1.at (s (3627)) - aL.r.at (s (1228)) + dl2.at (s (2673)) - dr1.at (s (2111)) - aR.r.at (s (335)) - dr2.at (s (121)));
    }
};

// ---- pitch: an NSDF tracker (McLeod) on the voice at about 12 kHz, and a shifter that reads a delay line a little faster or slower
// and hops back by exactly one period (cross-faded) to stay in place. It is a correction tool: small shifts, formants move with them.
struct Tuner
{
    double sr = 48000, decSr = 12000; int dec = 4, decCnt = 0, hop = 64, hopCnt = 0, W = 256, minLag = 15, maxLag = 171;
    Biquad aa1, aa2; std::vector<float> an, lin; int anW = 0, anMask = 1023;
    double f0 = 0, clarity = 0; bool voiced = false; int unvoicedFor = 0;
    Ring buf[2]; double nominal = 672, d = 672, dOld = 672, xf = 1, xfInc = 0.01, ratio = 1, target = 1;
    double note = -100, cents = 0; std::array<double, 12> chroma {}; int autoKey = -1;
    void prepare (double rate)
    {
        sr = rate; dec = std::max (1, (int) std::lround (sr / 12000.0)); decSr = sr / dec;
        aa1.lp (sr, decSr * 0.36, 0.54); aa2.lp (sr, decSr * 0.36, 1.31);
        minLag = (int) (decSr / 900.0); maxLag = (int) (decSr / 70.0) + 2; W = (int) (decSr * 0.022); hop = std::max (16, (int) (decSr * 0.005));
        an.assign (1024, 0.0f); lin.assign ((size_t) (W + maxLag + 4), 0.0f); nsdf.assign ((size_t) maxLag + 4, 0.0);
        nominal = std::round (0.014 * sr); for (auto& b : buf) b.init ((int) (0.040 * sr));
        reset();
    }
    void reset()
    {
        aa1.reset(); aa2.reset(); std::fill (an.begin(), an.end(), 0.0f); anW = decCnt = hopCnt = 0;
        for (auto& b : buf) b.clear(); d = dOld = nominal; xf = 1; ratio = target = 1; f0 = clarity = 0; voiced = false; note = -100; cents = 0; chroma.fill (0); autoKey = -1; unvoicedFor = 0;
    }
    int latency() const { return (int) nominal; }
    // feed the tracker (a mono sample at the nominal level). Returns true when a new estimate is ready.
    bool track (double x)
    {
        const double y = aa2.run (0, aa1.run (0, x));
        if (++decCnt < dec) return false;
        decCnt = 0; an[(size_t) anW] = (float) y; anW = (anW + 1) & anMask;
        if (++hopCnt < hop) return false;
        hopCnt = 0; analyse(); return true;
    }
    void analyse()
    {
        const int N = W + maxLag; double e = 0;
        for (int i = 0; i < N; ++i) { lin[(size_t) i] = an[(size_t) ((anW - N + i) & anMask)]; }
        for (int i = 0; i < W; ++i) e += lin[(size_t) i] * lin[(size_t) i];
        const bool loud = e / W > 1.0e-5;                                  // above about -50 dB at the nominal level
        if (! loud) { clarity = 0; voiced = false; ++unvoicedFor; return; }
        double best = 0, bestTau = 0, peakMax = 0; std::vector<double>& ns = nsdf;
        double m = e; for (int i = 0; i < W; ++i) m += lin[(size_t) (i + minLag - 1)] * lin[(size_t) (i + minLag - 1)];
        for (int tau = minLag - 1; tau <= maxLag; ++tau)
        {
            double acf = 0; const float* a = lin.data(); const float* b = a + tau;
            for (int i = 0; i < W; ++i) acf += a[i] * b[i];
            if (tau > minLag - 1) m += (double) b[W - 1] * b[W - 1] - (double) b[-1] * b[-1];
            ns[(size_t) tau] = m > 1.0e-12 ? 2 * acf / m : 0;
        }
        for (int tau = minLag; tau < maxLag; ++tau)
            if (ns[(size_t) tau] > ns[(size_t) tau - 1] && ns[(size_t) tau] >= ns[(size_t) tau + 1]) peakMax = std::max (peakMax, ns[(size_t) tau]);
        for (int tau = minLag; tau < maxLag; ++tau)
            if (ns[(size_t) tau] > ns[(size_t) tau - 1] && ns[(size_t) tau] >= ns[(size_t) tau + 1] && ns[(size_t) tau] >= 0.88 * peakMax)
            {
                const double a = ns[(size_t) tau - 1], b = ns[(size_t) tau], c = ns[(size_t) tau + 1], den = a - 2 * b + c;
                bestTau = tau + (std::abs (den) > 1.0e-12 ? 0.5 * (a - c) / den : 0); best = b; break;
            }
        clarity = best; voiced = loud && best > 0.62 && bestTau > 0;
        if (voiced) { f0 = decSr / bestTau; unvoicedFor = 0; } else ++unvoicedFor;
    }
    // pick the note to aim at. mask: the 12 pitch classes allowed (bit 0 = C). strength 0..1, speed in seconds.
    void aim (int mask, double strength)
    {
        if (! voiced) { target = 1; cents = 0; note = -100; return; }
        const double midi = 69 + 12 * std::log2 (f0 / 440.0);
        const int nr = (int) std::lround (midi); const double w = 1 - 2 * std::abs (midi - nr);
        for (auto& c : chroma) c *= 0.9995; chroma[(size_t) (((nr % 12) + 12) % 12)] += std::max (0.0, w);
        if (mask == 0) { mask = autoMask(); }
        if (! (std::abs (midi - note) < 0.62 && allowed (mask, (int) note)))
        {
            double bestD = 99; int bestN = nr;
            for (int n = nr - 3; n <= nr + 3; ++n) if (allowed (mask, n) && std::abs (midi - n) < bestD) { bestD = std::abs (midi - n); bestN = n; }
            note = bestN;
        }
        cents = (note - midi) * 100;
        target = std::pow (2.0, (note - midi) / 12.0 * std::min (1.0, strength));
    }
    static bool allowed (int mask, int n) { return (mask >> (((n % 12) + 12) % 12)) & 1; }
    // the major scale that holds most of what was sung so far (its relative minor has the same notes); chromatic until enough is heard
    int autoMask()
    {
        double total = 0; for (auto c : chroma) total += c;
        if (total < 40) { autoKey = -1; return 0xfff; }
        static const int maj[7] = { 0, 2, 4, 5, 7, 9, 11 }; double best = -1; int bk = 0;
        for (int k = 0; k < 12; ++k) { double s = 0; for (int i : maj) s += chroma[(size_t) ((k + i) % 12)]; s += 0.3 * chroma[(size_t) k] + 0.15 * chroma[(size_t) ((k + 7) % 12)]; if (s > best) { best = s; bk = k; } }
        autoKey = bk; int m = 0; for (int i : maj) m |= 1 << ((bk + i) % 12); return m;
    }
    // one sample through the shifter (both channels share the read position). active = false: a plain delay.
    void run (double& l, double& r, bool active, double speedCoef)
    {
        buf[0].push (l); buf[1].push (r);
        ratio = (active ? target : 1.0) + speedCoef * (ratio - (active ? target : 1.0));
        if (std::abs (ratio - 1) < 1.0e-7 && xf >= 1 && d == std::floor (d)) { l = buf[0].tap ((int) d); r = buf[1].tap ((int) d); return; }
        d += 1 - ratio; dOld += 1 - ratio;
        if (xf >= 1)
        {
            const double P = voiced && f0 > 60 ? sr / f0 : 0.008 * sr;
            if (d < nominal - 0.5 * P) hopBy (P, P); else if (d > nominal + 0.5 * P) hopBy (-P, P);
        }
        if (xf < 1)
        {
            xf = std::min (1.0, xf + xfInc); const double g = 0.5 - 0.5 * std::cos (kPi * xf);
            const double a0 = buf[0].sinc (dOld), a1 = buf[1].sinc (dOld);
            l = a0 + g * (buf[0].sinc (d) - a0); r = a1 + g * (buf[1].sinc (d) - a1);
        }
        else { l = buf[0].sinc (d); r = buf[1].sinc (d); }
    }
    void hopBy (double by, double P) { dOld = d; d += by; xf = 0; xfInc = 1.0 / std::max (32.0, std::min (P, 0.008 * sr)); }
    std::vector<double> nsdf;
};

// ---- compressor: gain computer in dB with a soft knee; the opto model lets go in two steps
struct Compressor
{
    int model = Fet; double att = 0, rel = 0, att2 = 0, rel2 = 0, ratio = 4, knee = 6, fast = 0, slow = 0, ms = 0, msA = 0, pk = 0, pkR = 0; bool rms = false;
    void prepare (double sr, int m)
    {
        model = m; fast = slow = ms = pk = 0; msA = coef (0.010, sr); pkR = coef (0.012, sr);
        switch (m)
        {
            case Fet:  att = coef (0.0015, sr); rel = coef (0.140, sr); ratio = 4.5; knee = 6;  rms = false; break;
            case Opto: att = coef (0.012, sr);  rel = coef (0.070, sr); ratio = 3.5; knee = 10; rms = true; att2 = coef (0.150, sr); rel2 = coef (1.2, sr); break;
            case Vca:  att = coef (0.004, sr);  rel = coef (0.150, sr); ratio = 4;   knee = 6;  rms = true; break;
            default:   att = coef (0.025, sr);  rel = coef (0.400, sr); ratio = 2.5; knee = 14; rms = true; break;
        }
    }
    double base() const { return rms ? -15.0 : -3.0; }                       // where the threshold starts, against the nominal level
    static double over (double inDb, double thr, double ratio, double knee)   // gain reduction in dB (positive)
    {
        const double x = inDb - thr;
        if (x <= -knee / 2) return 0;
        if (x >= knee / 2) return x * (1 - 1 / ratio);
        const double t = x + knee / 2; return (1 - 1 / ratio) * t * t / (2 * knee);
    }
    // key: the linked level (peak of both channels). Returns the gain reduction in dB.
    double run (double key, double thr)
    {
        double lvl;
        if (rms) { ms = key * key + msA * (ms - key * key); lvl = 10 * std::log10 (ms + 1.0e-12); }
        else { pk = key > pk ? key : key + pkR * (pk - key); lvl = lin2db (pk); }       // the peak, held across the cycles of a low note: the gain must not ride the waveform (that is distortion)
        const double want = over (lvl, thr, ratio, knee);
        fast = want + (want > fast ? att : rel) * (fast - want);
        if (model != Opto) return fast;
        slow = want + (want > slow ? att2 : rel2) * (slow - want);
        return 0.65 * fast + 0.35 * slow;
    }
    double makeup (double thr) const { return 0.9 * over (rms ? -20.0 : -8.0, thr, ratio, knee); }
};

// ---- 2x oversampling with polyphase allpass half-band filters (no latency to report; the phase moves a little, like any analogue stage)
struct Half
{
    double x0[2] = {}, y0[2] = {}, x1[2] = {}, y1[2] = {};
    static constexpr double a[2][2] = { { 0.07986642623635751, 0.5453536510711322 }, { 0.28382934487410993, 0.8344118914807379 } };
    void reset() { *this = Half(); }
    double path (int p, double x)
    {
        double* X = p == 0 ? x0 : x1; double* Y = p == 0 ? y0 : y1;
        for (int i = 0; i < 2; ++i) { const double y = a[p][i] * (x - Y[i]) + X[i]; X[i] = x; Y[i] = y; x = y; }
        return x;
    }
};
struct Over2
{
    Half up[2], dn[2];
    void reset() { for (auto& h : up) h.reset(); for (auto& h : dn) h.reset(); }
    template <class F> double run (int c, double x, F&& f)
    {
        const double s0 = f (up[c].path (0, x)), s1 = f (up[c].path (1, x));
        return 0.5 * (dn[c].path (1, s0) + dn[c].path (0, s1));
    }
};

// ---- a studio room: the voice convolved with an impulse response rendered from AZIMOTH (the room through its mic setup, the
// singer placed in it). Uniform partitions of 1024 samples: the room answers 1024 samples late, which is its pre-delay.
struct Convolver
{
    static constexpr int B = 1024, N = 2048, H = N + 2;            // H: floats per half spectrum (B + 1 complex)
    juce::dsp::FFT fft { 11 }; int P = 0, pos = 0, cur = 0;
    std::vector<float> ir[2], X, work, in2, inAcc, outL, outR, acc[2];
    // l, r: the impulse response at this sample rate
    void build (const float* l, const float* r, int len)
    {
        P = std::max (1, (len + B - 1) / B); work.assign ((size_t) 2 * N, 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            ir[c].assign ((size_t) P * H, 0.0f); const float* src = c == 0 ? l : r;
            for (int p = 0; p < P; ++p)
            {
                std::fill (work.begin(), work.end(), 0.0f);
                for (int i = 0; i < B && p * B + i < len; ++i) work[(size_t) i] = src[p * B + i];
                fft.performRealOnlyForwardTransform (work.data(), true);
                std::copy (work.begin(), work.begin() + H, ir[c].begin() + (size_t) p * H);
            }
            acc[c].assign ((size_t) H, 0.0f);
        }
        X.assign ((size_t) P * H, 0.0f); in2.assign ((size_t) N, 0.0f); inAcc.assign ((size_t) B, 0.0f); outL.assign ((size_t) B, 0.0f); outR = outL; pos = cur = 0;
    }
    void clear() { std::fill (X.begin(), X.end(), 0.0f); std::fill (in2.begin(), in2.end(), 0.0f); std::fill (inAcc.begin(), inAcc.end(), 0.0f); std::fill (outL.begin(), outL.end(), 0.0f); std::fill (outR.begin(), outR.end(), 0.0f); pos = 0; }
    void run (float x, double& l, double& r)
    {
        l = outL[(size_t) pos]; r = outR[(size_t) pos]; inAcc[(size_t) pos] = x;
        if (++pos == B) { pos = 0; block(); }
    }
    void block()
    {
        std::copy (in2.begin() + B, in2.end(), in2.begin()); std::copy (inAcc.begin(), inAcc.end(), in2.begin() + B);
        std::copy (in2.begin(), in2.end(), work.begin()); std::fill (work.begin() + N, work.end(), 0.0f);
        fft.performRealOnlyForwardTransform (work.data(), true);
        cur = (cur + 1) % P; std::copy (work.begin(), work.begin() + H, X.begin() + (size_t) cur * H);
        for (int c = 0; c < 2; ++c)
        {
            float* a = acc[c].data(); std::fill (a, a + H, 0.0f);
            for (int p = 0; p < P; ++p)
            {
                const float* x = X.data() + (size_t) ((cur - p + P) % P) * H; const float* h = ir[c].data() + (size_t) p * H;
                for (int k = 0; k < H; k += 2) { a[k] += x[k] * h[k] - x[k + 1] * h[k + 1]; a[k + 1] += x[k] * h[k + 1] + x[k + 1] * h[k]; }
            }
            std::copy (a, a + H, work.begin());
            for (int k = B + 1; k < N; ++k) { work[(size_t) 2 * k] = a[2 * (N - k)]; work[(size_t) 2 * k + 1] = -a[2 * (N - k) + 1]; }
            fft.performRealOnlyInverseTransform (work.data());
            std::copy (work.begin() + B, work.begin() + N, (c == 0 ? outL : outR).begin());
        }
    }
};
// ---- resonance suppressor. It looks for resonances the way an engineer hunts them with a narrow EQ, and then does what that
// engineer would do: a narrow cut at each one, only while it rings.
//   Looking: a spectrum of the voice every 10 ms (the audio itself is not delayed by this). Each bin is compared with the
//   voice's own smooth shape half an octave around it; what sticks out narrowly is a candidate. (The harmonics of a
//   sung note are bridged first: the line over their tops is what is compared.) A candidate must keep sticking out for a
//   second or two, across different notes and vowels, before it counts: a room mode, a ring in the mic, a honk.
//   Cutting: up to six bells (Q 7) sit on the strongest ones. Each cuts by what its resonance sticks out, and only while it
//   is actually sounding.
struct Resonances
{
    static constexpr int kSlots = 6;
    struct Slot { Biquad bp; double fc = 0, peak = 0, cutDb = 0, c = 0, cNow = 0; int bin = 0; bool on = false; };
    Slot slot[kSlots]; std::unique_ptr<juce::dsp::FFT> fft; int N = 2048, hop = 512, w = 0, since = 0, frames = 0, b0 = 8, b1 = 512;
    std::vector<float> ring, win, buf; std::vector<double> raw, ldb, env, avg, pre; double sr = 48000, total = 0, att = 0, rel = 0, avgA = 0, cStep = 0;
    void prepare (double rate)
    {
        sr = rate; const int order = std::max (10, std::min (14, 11 + (int) std::lround (std::log2 (sr / 48000.0)))); N = 1 << order; hop = N / 4;
        fft = std::make_unique<juce::dsp::FFT> (order); ring.assign ((size_t) N, 0.0f); buf.assign ((size_t) 2 * N, 0.0f); win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * kPi * i / N));
        ldb.assign ((size_t) N / 2 + 2, -120.0); env = ldb; raw = ldb; avg.assign ((size_t) N / 2 + 1, 0.0); pre.assign ((size_t) N / 2 + 2, 0.0);
        b0 = std::max (4, (int) (220.0 * N / sr)); b1 = std::min (N / 2 - 2, (int) (11000.0 * N / sr));
        const double hopS = hop / sr; att = coef (0.030, 1 / hopS); rel = coef (0.150, 1 / hopS); avgA = 1 - coef (1.5, 1 / hopS); cStep = 1.0 / hop;
        for (auto& sl : slot) { sl = Slot(); } w = since = frames = 0; total = 0;
    }
    void run (double& l, double& r, double depth, double f0, double& remL, double& remR)
    {
        ring[(size_t) w] = (float) (0.5 * (l + r)); w = (w + 1) & (N - 1);
        double sl = 0, sr2 = 0;
        for (auto& s : slot) if (s.on) { s.cNow += (s.c - s.cNow) * cStep * 4; sl += s.cNow * s.bp.run (0, l); sr2 += s.cNow * s.bp.run (1, r); }
        l -= sl; r -= sr2; remL = sl; remR = sr2;
        if (++since >= hop) { since = 0; analyse (depth, f0); }
    }
    void analyse (double depth, double f0)
    {
        double energy = 0;
        for (int i = 0; i < N; ++i) { const float v = ring[(size_t) ((w + i) & (N - 1))]; energy += v * v; buf[(size_t) i] = v * win[(size_t) i]; }
        std::fill (buf.begin() + N, buf.end(), 0.0f); fft->performFrequencyOnlyForwardTransform (buf.data());
        const bool singing = energy / N > 2e-5;
        const int lo = std::max (2, (int) (b0 / 1.45)), hi = std::min (N / 2 - 1, (int) (b1 * 1.45));
        for (int b = lo - 1; b <= hi + 1; ++b) raw[(size_t) b] = 20 * std::log10 ((double) buf[(size_t) b] + 1e-9);
        // a sung note is a comb of harmonics: what matters is the line over their tops (what the throat, the room and the
        // microphone do to them). So each bin takes the highest value within a little over half a harmonic spacing.
        const int half = f0 > 50 ? std::max (2, std::min (40, (int) std::lround (0.6 * f0 * N / sr))) : 2;
        for (int b = lo; b <= hi; ++b) { double m = -200; for (int j = std::max (lo - 1, b - half); j <= std::min (hi + 1, b + half); ++j) m = std::max (m, raw[(size_t) j]); ldb[(size_t) b] = m; }
        pre[(size_t) lo] = 0; for (int b = lo; b <= hi; ++b) pre[(size_t) b + 1] = pre[(size_t) b] + ldb[(size_t) b];
        for (int b = b0; b <= b1; ++b)
        {   // the voice's smooth shape around this bin (a third of an octave either side), and how far the bin is over it
            const int a = std::max (lo, (int) (b / 1.41)), z = std::min (hi, (int) (b * 1.41) + 1);
            env[(size_t) b] = (pre[(size_t) z + 1] - pre[(size_t) a]) / (z + 1 - a);
            if (! singing) continue;
            avg[(size_t) b] += avgA * (std::max (-6.0, std::min (15.0, ldb[(size_t) b] - env[(size_t) b])) - avg[(size_t) b]);
        }
        if (singing && (++frames & 7) == 0) choose();
        total = 0;
        for (auto& s : slot)
        {
            if (! s.on) continue;
            // how far it sticks out right now (it is only cut while it rings), against how far it sticks out as a rule
            const int b = s.bin; const double nowOver = ldb[(size_t) b] - env[(size_t) b];
            const double want = singing ? std::max (0.0, std::min (9.0, std::min ((s.peak - 1.0) * 1.5, nowOver * 1.1))) * depth : 0.0;
            s.cutDb = want + (want > s.cutDb ? att : rel) * (s.cutDb - want); if (s.cutDb < 0.02) s.cutDb = 0;
            s.c = 1 - db2lin (-s.cutDb); total += s.cutDb;
        }
    }
    void choose()
    {   // the strongest standing peaks get a bell each; a bell stays on its resonance for as long as that is still there
        for (auto& s : slot) if (s.on)
        {
            int best = s.bin; for (int b = std::max (b0 + 1, s.bin - 2); b <= std::min (b1 - 1, s.bin + 2); ++b) if (avg[(size_t) b] > avg[(size_t) best]) best = b;
            s.peak = avg[(size_t) best];
            if (s.peak < kResoOver) { if (s.cutDb == 0) s.on = false; else s.peak = 0; }
            else if (best != s.bin && s.cutDb == 0) place (s, best);
        }
        for (int n = 0; n < kSlots; ++n)
        {
            int best = -1; double bv = kResoOver + 1.0;
            for (int b = b0 + 1; b < b1; ++b)
            {
                if (avg[(size_t) b] < bv || avg[(size_t) b] < avg[(size_t) b - 1] || avg[(size_t) b] < avg[(size_t) b + 1]) continue;
                bool taken = false; for (auto& s : slot) if (s.on && std::abs (std::log2 ((double) b / s.bin)) < 1.0 / 6.0) taken = true;
                if (! taken) { bv = avg[(size_t) b]; best = b; }
            }
            if (best < 0) break;
            Slot* free = nullptr; for (auto& s : slot) if (! s.on) { free = &s; break; }
            if (free == nullptr) break;
            place (*free, best); free->peak = bv; free->on = true; free->cutDb = free->c = free->cNow = 0;
        }
    }
    void place (Slot& s, int bin) { s.bin = bin; s.fc = bin * sr / N; s.bp.bp (sr, s.fc, 7.0); s.bp.reset(); }
};

struct Meters
{
    std::atomic<float> act[kStages] {}; std::atomic<float> in { 0 }, out { 0 }, voice { 0 }, grDb { 0 }, matchDb { 0 }, cents { 0 }, limDb { 0 }, gr1Db { 0 }, gr2Db { 0 }, essDb { 0 }, ploDb { 0 }, rideDb { 0 }, resDb { 0 }, dbg[3] {};
    std::atomic<int> autoKey { -1 }, note { -100 };
    std::atomic<float> peakDb { 0 }; std::atomic<bool> peakOk { false };   // PEAK: how much higher the chain leaves the peaks over the loudness (last 10 s, before the safety limiter)
};

struct Control                                   // what the processor hands the engine each block
{
    double amount = 0;                           // 0..1
    double stage[kStages] = {};                  // each stage's amount (the preset's curve and the trim already in)
    int keyMask = 0;                             // 0 = find the key
    double speedMs = 25; int dlyTime = Slap, dlyStyle = 1, space = PlateSp; double bpm = 120;
    double dlyLevel = 0;                         // the delay's level, 0..1.5 (a preset sets it; DELAY LEVEL in ADVANCED changes it without touching the reverb)
    bool match = true, live = false;
    int listen = 0;                              // 1: only what the de-esser removes; 2: only what the resonance suppressor removes
};

class Engine
{
public:
    Meters meters;
    Convolver* room = nullptr; int roomIdx = -1;        // the studio that is loaded (the processor owns it and swaps it in)
    void prepare (double rate, int maxBlock)
    {
        sr = rate; tuner.prepare (sr); la = (int) std::round (0.002 * sr);
        { const double f[1] = { 90.0 }; hpK.prepare (sr, 1, f, true); for (auto& s : hpS) s.prepare (hpK); hpWant.store (false); }
        dryL.init ((int) (0.05 * sr) + hpK.latency()); dryR.init ((int) (0.05 * sr) + hpK.latency()); limL.init (la + 8); limR.init (la + 8);
        dblL.init ((int) (0.08 * sr)); dblR.init ((int) (0.08 * sr)); for (int c = 0; c < 2; ++c) dseg[c].prepare (sr, 2.1, (uint64_t) (11 + c)); pre.init ((int) (0.12 * sr));
        plate.init (sr); matcher.prepare (sr); peakChange.prepare (sr);
        tmpDry[0].assign ((size_t) maxBlock + 16, 0.0f); tmpDry[1] = tmpDry[0]; tmpMix = tmpDry[0];
        resos.prepare (sr);
        scoreRing.init ((int) (0.05 * sr)); vowelA = 1 - coef (1.5, sr); sibFcA = 1 - coef (0.08, sr); sibRelA = 1 - coef (0.25, sr); essAhead = (int) (0.003 * sr); sibA = coef (0.0025, sr); zcA = coef (0.002, sr); sungA = coef (0.020, sr); sungS = 1 - coef (0.8, sr);
        pSlow = coef (0.200, sr); pA = coef (0.004, sr); pAtt = coef (0.002, sr); pRel = coef (0.060, sr); rideA = coef (0.120, sr); rideS = coef (0.300, sr);
        gA = coef (0.001, sr); gR = coef (0.150, sr); bA = coef (0.030, sr); dA = coef (0.030, sr); dS = coef (0.050, sr); eA = coef (0.002, sr); eAtt = coef (0.0012, sr); eRel = coef (0.025, sr);
        hA = coef (0.020, sr); duA = coef (0.005, sr); duR = coef (0.250, sr); aRel = coef (0.100, sr);
        envA = coef (0.030, sr); refUp = coef (0.35, sr); refDn = coef (4.0, sr);
        reset();
    }
    void reset()
    {
        tuner.reset(); peakChange.reset(); for (auto* r : { &dryL, &dryR, &limL, &limR, &dblL, &dblR, &pre }) r->clear(); for (auto& d : dseg) d.reset(); dlyA = dlyB = 0; plate.clear(); matcher.reset();
        for (auto* b : { &hpf, &hpf2, &dcHp, &ploLp, &sibBp, &vowBp, &zcHp, &dynMudBp, &dynHarshBp, &dynMud, &dynHarsh, &essDet, &essB1, &essB2, &body, &mud, &pres, &air, &airAtt, &tapeLo, &tapeHi, &dblHp, &sendHp, &revLp }) b->reset();
        over.reset(); c1.prepare (sr, voice.c1); c2.prepare (sr, voice.c2); cp.prepare (sr, Fet); ploLoE = ploAllE = ploGr = ploSlow = 0; rideMs = 0; rideDb = 0;
        envMs = 0; refDb = -90; refSeen = 0; norm = 1; startPk = 0; startDb = -90; settle = 0.4 * sr; gateG = 1; gateHold = 0; breathG = 1; essFull = essHi = 0; essGr = 0; sibE = vowE = zc = zPrev = 0; sungDb = kNominalDb; scoreRing.clear(); vowelTone = -11; vowelSeen = 0; sibFc = 7000; sibRel = -8; sibSeen = 0; mudE = harshE = fullE = 0; mudGr = harshGr = 0;
        heatE = 0; duckE = 0; lastSig = -1; limG = 1; matchG = 1; mixG = 0; lfo1 = lfo2 = 0; inPk = outPk = 0; for (auto& s : sm) s = 0; for (auto& a : actS) a = 0; first = true;
    }
    void setVoice (const Voice& v) { voice = v; c1.prepare (sr, v.c1); c2.prepare (sr, v.c2); }
    int latency (bool live) const { return live ? 0 : tuner.latency() + hpK.latency() + la; }
    // the low cut outside LIVE is linear phase: when it moves, the message thread designs it
    void redesignIfWanted() { if (hpWant.exchange (false) && ! hpK.redesign()) hpWant.store (true); }

    void process (float* L, float* R, int n, const Control& ctl)
    {
        listen = ctl.listen;
        const bool live = ctl.live;
        int done = 0;
        while (done < n)
        {
            const int m = std::min (32, n - done);
            const double mix0 = mixG; update (ctl);
            for (int i = 0; i < m; ++i)
            {
                tmpMix[(size_t) (done + i)] = (float) (mix0 + (mixG - mix0) * (i + 1) / m);
                sample (L[done + i], R[done + i], tmpDry[0][(size_t) (done + i)], tmpDry[1][(size_t) (done + i)], ctl, live, live ? 0 : tuner.latency() + hpK.latency());
            }
            done += m;
        }
        // level match: compare what came in with what goes out, and bring the processed voice to the same loudness
        if (refSeen > settle + 0.2 * sr && ctl.listen == 0) matcher.analyse (tmpDry[0].data(), tmpDry[1].data(), L, R, n);     // (not while the level is still being found)
        const double want = ctl.listen != 0 ? 4.0 : (ctl.match ? db2lin (matcher.getGainDb()) : 1.0);                               // (what is removed is quiet: +12 dB to hear it)
        const double step = (want - matchG) * (1 - coef (0.25, sr / std::max (1, n)));
        const double g0 = matchG, g1 = matchG + step; matchG = g1;
        const double ceil = 0.891;                                       // -1 dBFS
        for (int i = 0; i < n; ++i)
        {
            const double g = g0 + (g1 - g0) * i / n, mx = ctl.listen != 0 ? 1.0 : tmpMix[(size_t) i];
            double l = tmpDry[0][(size_t) i] + mx * (L[i] * g - tmpDry[0][(size_t) i]), r = tmpDry[1][(size_t) i] + mx * (R[i] * g - tmpDry[1][(size_t) i]);
            if (ctl.listen == 0) peakChange.push (tmpDry[0][(size_t) i], tmpDry[1][(size_t) i], l, r);      // PEAK: the voice as it came in against the chain's, before the safety limiter
            if (mx > 0)
            {   // safety limiter (only once the chain is in)
                const double pk = std::max (std::abs (l), std::abs (r)), wantG = pk > ceil ? ceil / pk : 1.0;
                limG = wantG < limG ? wantG + limAtt * (limG - wantG) : wantG + limRel * (limG - wantG);
                if (! live) { limL.push (l); limR.push (r); l = limL.tap (la); r = limR.tap (la); }
                const double lg = 1 + mx * (limG - 1); l *= lg; r *= lg; limMin = std::min (limMin, lg);
                l = std::max (-ceil, std::min (ceil, l)); r = std::max (-ceil, std::min (ceil, r));       // (nothing over -1 dBFS, whatever comes in)
            }
            else if (! live) { limL.push (l); limR.push (r); l = limL.tap (la); r = limR.tap (la); }
            L[i] = (float) l; R[i] = (float) r;
            outPk = std::max (std::max (std::abs (l), std::abs (r)), outPk * pkRel);
        }
        meters.limDb.store ((float) -lin2db (limMin)); limMin = 1;
        { bool ok = false; const double d = peakChange.change (ok); meters.peakDb.store ((float) d); meters.peakOk.store (ok); }
        meters.matchDb.store ((float) lin2db (matchG)); meters.out.store ((float) outPk); meters.in.store ((float) inPk);
        for (int s = 0; s < kStages; ++s) meters.act[s].store ((float) clamp01 (actS[s]));
        meters.autoKey.store (tuner.autoKey); meters.cents.store ((float) tuner.cents); meters.note.store ((int) tuner.note);
    }
    double referenceDb() const { return refDb; }

private:
    void update (const Control& ctl)
    {
        // stage amounts move smoothly; a stage at exactly 0 is skipped (the chain at 0 is the dry voice)
        for (int s = 0; s < kStages; ++s) { const double t = ctl.stage[s]; sm[s] = first ? t : t + 0.9 * (sm[s] - t); if (t == 0 && sm[s] < 1.0e-4) sm[s] = 0; }
        first = false;
        double sig = ctl.space * 7.0 + ctl.dlyTime * 13.0 + ctl.dlyStyle * 17.0 + ctl.dlyLevel * 23.0 + voice.dlyAge * 0.37 + voice.dlyFb * 0.11 + ctl.bpm + ctl.speedMs * 0.001 + (ctl.live ? 0.5 : 0.0) + mudGr * 3.1 + harshGr * 5.3; for (int s = 0; s < kStages; ++s) sig = sig * 1.37 + sm[s]; sig += std::round (sibFc / 100.0) * 0.731;
        keyMask = ctl.keyMask; mixG = clamp01 (ctl.amount / 0.02);
        if (sig == lastSig) return;                       // nothing moved: the filters stay as they are
        lastSig = sig;
        limAtt = coef (ctl.live ? 0.00005 : 0.0006, sr); limRel = coef (0.080, sr); pkRel = coef (0.30, sr);
        const double sT = sm[Tone];
        if (sT > 0)
        {
            { const double f = 20 + (voice.hpf - 20) * std::min (1.0, 2 * sT); hpf.hp (sr, f, 0.541); hpf2.hp (sr, f, 1.307);
              const double fq = std::exp (std::round (std::log (f) / 0.02) * 0.02);      // (the linear one in 2 % steps: fewer redesigns while it moves)
              if (hpK.want (&fq)) hpWant.store (true); }
            body.bell (sr, voice.bodyHz, voice.bodyDb * sT, 0.9); mud.bell (sr, voice.mudHz, voice.mudDb * sT, 1.2);
            pres.bell (sr, voice.presHz, voice.presDb * sT, 0.8); air.shelf (sr, voice.airHz, voice.airDb * sT, true, 1.25); airAtt.shelf (sr, voice.airHz * 0.7, -voice.airAtten * sT, true, 0.55);
            dynMudBp.bp (sr, 280, 1.0); dynHarshBp.bp (sr, 3200, 1.2);
            dynMud.bell (sr, 280, -mudGr, 1.0); dynHarsh.bell (sr, 3200, -harshGr, 1.4);
        }
        if (sm[DeEss] > 0) { essDet.bp (sr, sibFc, 1.0); essB1.bp (sr, sibFc, 1.4); }   // the sibilance band, centred where this singer's S is (7 kHz until it is known)
        if (sm[Heat] > 0) { tapeLo.shelf (sr, 110, 1.2 * std::min (1.0, sm[Heat]), false); tapeHi.shelf (sr, 11000, -1.0 * std::min (1.0, sm[Heat]), true); }
        dcHp.hp (sr, 22); dblHp.hp (sr, 180); ploLp.lp (sr, 150); sibBp.bp (sr, 7000, 0.9); vowBp.bp (sr, 1500, 0.6); zcHp.hp (sr, 300);
        sendHp.hp (sr, 420);                       // the reverb and delay never get the voice's low end (the old studio trick: they stay clear of the body)
        static const double t60[3] = { 1.7, 0.55, 2.9 }, damp[3] = { 6000, 5000, 4200 }, bw[3] = { 9500, 8000, 8000 };
        space = ctl.space; const int sp = std::max (0, std::min (2, ctl.space));
        plate.tune (t60[sp] * voice.revSize, bw[sp], damp[sp]);
        preSamples = (sp == RoomSp ? 0.008 : (sp == HallSp ? 0.035 : voice.revPre / 1000.0)) * sr;
        const double beat = 60.0 / std::max (40.0, std::min (300.0, ctl.bpm));
        static const double beats[5] = { 0, 0.25, 0.5, 0.75, 1.0 };
        const double sec = ctl.dlyTime == Slap ? 0.110 : beat * beats[std::max (0, std::min (4, ctl.dlyTime))];
        dlyFb = ctl.dlyTime == Slap ? 0.0 : voice.dlyFb;
        { const double lv = std::max (0.0, std::min (1.5, ctl.dlyLevel)); if (lv <= 0 && dlyLevel > 0) { for (auto& d : dseg) d.reset(); dlyA = dlyB = 0; }   // switched off: what it held must not come back later
          dlyLevel = lv; }
        // The delay: one pass of RECALL's machine a side, in the ping-pong loop, so every repeat goes through the machine again
        // and ages the way it does there. What comes back is kept clear of the voice: nothing under 250 Hz, and a top that
        // suits the machine (the dark ones bring their own).
        {
            static const double top[recall::kStyles] = { 6500, 9000, 20000, 20000, 9000, 10000, 20000, 20000 };
            const int st = std::max (0, std::min (recall::kStyles - 1, ctl.dlyStyle));
            for (auto& d : dseg)
            {
                if (d.style != st) d.setStyle (st);
                d.setAge (voice.dlyAge); d.setFeedbackFilters (250.0, top[st]); d.setLoopGain (std::sqrt (std::max (0.0, dlyFb)));   // the loop passes both sides once a round
                d.setTarget (std::min (2.0, sec) * sr);
            }
        }
        speedCoef = coef (std::max (0.001, ctl.speedMs / 1000.0), sr);
        // (gentle: at the working level the peaks only lean into the curve; it is warmth first, grit only where a preset pushes it)
        heatDrive = 1 + 2.2 * sm[Heat] * voice.heatDrive; heatPre = heatDrive * 0.85; heatPost = 1.0 / (0.85 * std::pow (heatDrive, 0.80)); heatBias = 0.08 * std::min (1.0, sm[Heat]); heatB0 = std::tanh (heatBias);
    }

    void sample (float& Lf, float& Rf, float& dryOutL, float& dryOutR, const Control&, bool live, int lat)
    {
        double l = Lf, r = Rf;
        remEssL = remEssR = remResL = remResR = 0;
        // the untouched voice, delayed by the chain's latency (for the fade at the bottom of the knob and for level match)
        dryL.push (l); dryR.push (r); dryOutL = (float) dryL.tap (lat); dryOutR = (float) dryR.tap (lat);
        const double key0 = std::max (std::abs (l), std::abs (r)); inPk = std::max (key0, inPk * pkRel);
        const double mono0 = 0.5 * (l + r);
        // ---- how loud is this voice? (silence doesn't count; the start converges fast)
        const double p0 = 0.5 * (l * l + r * r);                               // (the power of both channels, not of their sum: a voice that is out of phase between left and right is still a voice)
        envMs = p0 + envA * (envMs - p0);
        const double envDb = 10 * std::log10 (envMs + 1.0e-12);
        // The first sound after a fresh start. The smoothed level above needs some 30 ms to rise. While it was still low the
        // voice was taken for a very quiet one and turned up by up to 50 dB (the gain had even crept all the way up during
        // the silence before the first note): the first milliseconds hit the compressors and the limiter at full scale, a
        // click, and they then held the voice down for the next half second. Now the first 50 ms of sound run at the gain
        // of a normally recorded voice, only turned down if the peaks already say it is a loud one; then the level is
        // known and the gain goes there over a few milliseconds.
        const double warm = 0.05 * sr;
        if (refSeen < settle) startPk = std::max (key0, startPk);
        if (envDb > -65)
        {
            refSeen += 1;
            if (refSeen < warm) startDb = std::max (startDb, envDb);                    // listening: the level so far
            else if (refSeen < settle) { refDb = std::max (refDb, std::max (envDb, startDb)); }   // the first notes: straight to their level
            else if (envDb > refDb) refDb += (1 - refUp) * (envDb - refDb);
            else if (envDb > refDb - 25) refDb += (1 - refDn) * (envDb - refDb);
        }
        const double wantNorm = db2lin (std::max (-30.0, std::min (50.0, kNominalDb - (refDb - 3.0))));
        if (refSeen < warm) norm = std::min (1.0, db2lin (kNominalDb - (20 * std::log10 (startPk + 1.0e-9) - 12.0 - 3.0)));   // (a voice's level is about 12 dB under its peaks)
        else norm += (refSeen < settle ? 0.004 : 0.0005) * (wantNorm - norm);
        l *= norm; r *= norm;
        const double mono = 0.5 * (l + r), lvlDb = envDb + lin2db (norm);
        const double v = clamp01 ((lvlDb + 46) / 26); meters.voice.store ((float) v);

        // ---- pitch tracker (always listening: it also tells the gate what is breath)
        if (tuner.track (mono)) tuner.aim (keyMask, sm[Tune]);

        // ---- is this an S? Decided here, on the voice before the tuner's delay, so the de-esser further down knows a few
        // milliseconds ahead. An S is hiss: loud in the 5-10 kHz band against the vowel band, crossing zero thousands of times
        // a second, and without a pitch. A bright vowel fails the last two; a breath fails the first.
        if (sm[DeEss] > 0)
        {
            const double sb = sibBp.run (0, mono), vb = vowBp.run (0, mono), z = zcHp.run (0, mono);
            sibE = sb * sb + sibA * (sibE - sb * sb); vowE = vb * vb + sibA * (vowE - vb * vb);
            const double cross = (z >= 0) != (zPrev >= 0) ? 1.0 : 0.0; zPrev = z; zc = cross + zcA * (zc - cross);
            const double ratio = 10 * std::log10 ((sibE + 1e-12) / (vowE + 1e-12)), zcrHz = zc * sr * 0.5;
            const double pitched = tuner.voiced ? clamp01 ((tuner.clarity - 0.70) / 0.2) : 0.0;
            // learning the singer (and the microphone): how bright their sung notes are. An S is judged against that, so a dark
            // recording and a bright one are treated alike.
            if (pitched > 0.8 && vowE > 3e-5) { vowelTone += vowelA * (ratio - vowelTone); vowelSeen += 1; }
            const double r0 = vowelSeen > 0.5 * sr ? std::max (-10.0, std::min (6.0, vowelTone + kSibAbove)) : kSibRatio;
            const double sc = sibE > 2e-7 ? clamp01 ((ratio - r0) / 4.0) * clamp01 ((zcrHz - kSibZc) / 1500.0) * (1 - 0.7 * pitched) : 0.0;
            // ...and where their S sits: the cut follows it (between 5 and 9.5 kHz)
            if (sc > 0.6) sibFc += sibFcA * (std::max (5000.0, std::min (9500.0, zcrHz * kSibFcScale)) - sibFc);
            scoreRing.push (sc); meters.dbg[0].store ((float) ratio); meters.dbg[1].store ((float) zcrHz);
        }

        // ---- GATE: quiet between phrases, and breaths turned down
        if (sm[Gate] > 0)
        {
            const double s = sm[Gate], thr = -42 + 9 * std::min (1.0, s), range = 30 * std::min (1.0, s);
            double want = 1;
            if (lvlDb < thr) { if (gateHold > 0) --gateHold; else want = db2lin (-std::min (range, (thr - lvlDb) * 1.5)); } else gateHold = (int) (0.06 * sr);
            gateG = want + (want > gateG ? gA : gR) * (gateG - want);
            const bool breath = ! tuner.voiced && tuner.unvoicedFor > 12 && lvlDb > thr && lvlDb < -14;
            const double bw = breath ? db2lin (-8 * std::min (1.0, s)) : 1.0;
            breathG = bw + bA * (breathG - bw);
            l *= gateG * breathG; r *= gateG * breathG;
            act (Gate, -lin2db (gateG * breathG) / 14.0);
        } else act (Gate, 0);

        // ---- TUNE (a plain delay when it has nothing to do; skipped in LIVE)
        if (! live)
        {
            const bool on = sm[Tune] > 0;
            tuner.run (l, r, on, speedCoef);
            act (Tune, on && tuner.voiced ? std::abs (tuner.cents) / 45.0 * std::min (1.0, sm[Tune] * 2) + 0.12 : 0);
        } else act (Tune, 0);

        // ---- clean-up: high-pass, and two bands that only cut when they stick out (mud, harshness)
        double toneDyn = 0;
        if (! live && ! (sm[Tone] > 0)) { float b[2]; hpS[0].tick ((float) l, b, 1); l = b[0] + b[1]; hpS[1].tick ((float) r, b, 1); r = b[0] + b[1]; }   // (no cut: still as late as the dry)
        if (sm[Tone] > 0)
        {
            if (live) { l = hpf2.run (0, hpf.run (0, l)); r = hpf2.run (1, hpf.run (1, r)); }      // LIVE: no latency to spare
            else { float b[2]; hpS[0].tick ((float) l, b, 1); l = b[1]; hpS[1].tick ((float) r, b, 1); r = b[1]; }   // linear phase: no peaks raised by the cut
            {   // de-plosive: a P or B is a sudden thump below 150 Hz with little above it. For as long as it lasts, the lows are turned down.
                const double pl = ploLp.run (0, l), pr = ploLp.run (1, r), lo = 0.5 * (pl + pr), all = 0.5 * (l + r);
                ploLoE = lo * lo + pA * (ploLoE - lo * lo); ploAllE = all * all + pA * (ploAllE - all * all);
                const double share = 10 * std::log10 ((ploLoE + 1e-12) / (ploAllE + 1e-12));           // 0 dB = nothing but lows
                ploSlow = ploLoE + pSlow * (ploSlow - ploLoE);                                         // a low sung note is steady; a pop jumps out of nowhere
                const bool burst = ploLoE > 4.0 * ploSlow;
                const double want = burst && ploLoE > 1e-5 ? std::min (12.0 * std::min (1.0, sm[Tone] * 2), std::max (0.0, (share + 2.5) * 5.0)) : 0;
                ploGr = want + (want > ploGr ? pAtt : pRel) * (ploGr - want);
                const double cut = 1 - db2lin (-ploGr); l -= cut * pl; r -= cut * pr; meters.ploDb.store ((float) ploGr);
            }
            const double m2 = 0.5 * (l + r), mb = dynMudBp.run (0, m2), hb = dynHarshBp.run (0, m2);
            fullE = m2 * m2 + dA * (fullE - m2 * m2); mudE = mb * mb + dA * (mudE - mb * mb); harshE = hb * hb + dA * (harshE - hb * hb);
            const double mr = 10 * std::log10 ((mudE + 1e-12) / (fullE + 1e-12)), hr = 10 * std::log10 ((harshE + 1e-12) / (fullE + 1e-12));
            const double s = std::min (1.0, sm[Tone]), wm = fullE > 1e-7 ? std::min (5.0 * s, std::max (0.0, (mr + 5.0) * 0.8)) : 0, wh = fullE > 1e-7 ? std::min (5.0 * s, std::max (0.0, (hr + 9.0) * 0.8)) : 0;
            mudGr = wm + dS * (mudGr - wm); harshGr = wh + dS * (harshGr - wh);
            l = dynHarsh.run (0, dynMud.run (0, l)); r = dynHarsh.run (1, dynMud.run (1, r));
            if (voice.reso > 0)
            {
                resos.run (l, r, voice.reso * std::min (1.0, sm[Tone] * 1.5), tuner.voiced ? tuner.f0 : 0.0, remResL, remResR);
                meters.resDb.store ((float) resos.total);
            }
            toneDyn = (mudGr + harshGr) / 8.0 + resos.total / 20.0;
        }

        // ---- COMP: a fast one for the peaks, then a slow one that levels the performance
        if (sm[Comp] > 0)
        {
            const double s = sm[Comp];
            if (voice.ride > 0)
            {   // riding the fader first: quiet phrases come up and loud ones down a few dB, slowly, so the compressors have less to do
                const double m = 0.5 * (l + r); rideMs = m * m + rideA * (rideMs - m * m);
                const double lv = 10 * std::log10 (rideMs + 1e-12), range = 5.0 * std::min (1.0, s) * voice.ride;
                if (lv > kNominalDb - 22) { const double want = std::max (-range, std::min (range, (kNominalDb - 1.0 - lv) * 0.6)); rideDb = want + rideS * (rideDb - want); }
                const double g = db2lin (rideDb); l *= g; r *= g; meters.rideDb.store ((float) rideDb);
            }
            const double inL = l, inR = r;
            const double t1 = c1.base() - 8 * s * voice.c1Depth, t2 = c2.base() - 6.5 * s * voice.c2Depth;
            const double g1 = voice.c1Depth > 0 ? c1.run (std::max (std::abs (l), std::abs (r)), t1) : 0;
            const double k1 = db2lin (-g1 + (voice.c1Depth > 0 ? c1.makeup (t1) : 0)); l *= k1; r *= k1;
            const double g2 = voice.c2Depth > 0 ? c2.run (std::max (std::abs (l), std::abs (r)), t2) : 0;
            const double k2 = db2lin (-g2 + (voice.c2Depth > 0 ? c2.makeup (t2) : 0)); l *= k2; r *= k2;
            if (voice.parallel > 0)
            {   // parallel compression: a copy squeezed hard and tucked under the voice. It fills in the quiet details and leaves the peaks alone.
                const double gp = cp.run (std::max (std::abs (inL), std::abs (inR)), -26.0), kp = db2lin (-gp + 7.0) * 0.30 * voice.parallel * std::min (1.0, s);
                l += kp * inL; r += kp * inR;
            }
            act (Comp, (g1 + g2) / 14.0); grNow = g1 + g2; meters.gr1Db.store ((float) g1); meters.gr2Db.store ((float) g2);
        } else { act (Comp, 0); grNow = 0; }
        meters.grDb.store ((float) grNow);

        // (the de-esser measures here, after the compressors and before the EQ: how loud is the hiss band against the sung level?
        // Only what sticks out over its allowance is taken off, so soft S's are left alone and loud ones land at the same level.)
        if (sm[DeEss] > 0)
        {
            const double full = 0.5 * (l + r), det = essDet.run (0, full);
            essHi = det * det + eA * (essHi - det * det); essFull = full * full + sungA * (essFull - full * full);
            const double band = 10 * std::log10 (essHi + 1e-12), lvl = 10 * std::log10 (essFull + 1e-12);
            if (tuner.voiced && lvl > kNominalDb - 20) sungDb += sungS * (lvl - sungDb);               // the level of the sung notes (slow)
            const int D = live ? 0 : tuner.latency(), ahead = live ? 0 : essAhead;
            const double sc0 = std::max (scoreRing.tap (D), scoreRing.tap (D - ahead));                    // (now, or coming in a moment)
            const double sc = clamp01 ((sc0 - 0.3) / 0.4);                                                  // a half-hearted match is not an S: nothing happens
            // how loud this singer's S's usually are against their sung notes: the allowance follows it, so a voice with hot S's is not
            // flattened and one with soft S's is left alone
            if (sc > 0.7) { sibRel += sibRelA * ((band - sungDb) - sibRel); sibSeen += 1; }
            const double line = sibSeen > 0.12 * sr ? std::max (sungDb - (kSibOver + 4), sungDb + sibRel - kSibTrim) : sungDb - kSibOver;
            const double s = std::min (1.0, sm[DeEss]), over = band - line;
            const double want = sc * std::min (8.0 * s, std::max (0.0, over) * (0.40 + 0.35 * s));
            essGr = want + (want > essGr ? eAtt : eRel) * (essGr - want);
            meters.dbg[2].store ((float) sc);
        }
        // ---- TONE: body, mud, presence, air
        if (sm[Tone] > 0)
        {
            l = air.run (0, pres.run (0, mud.run (0, body.run (0, l)))); r = air.run (1, pres.run (1, mud.run (1, body.run (1, r))));
            if (voice.airAtten > 0) { l = airAtt.run (0, l); r = airAtt.run (1, r); }
            act (Tone, 0.72 * std::min (1.0, sm[Tone]) * (0.75 + 0.25 * v) + 0.5 * toneDyn);
        } else act (Tone, 0);

        // ---- DE-ESS (after the compressors and the air boost, which both bring the s's up): when the top outweighs the rest, pull it down
        if (sm[DeEss] > 0)
        {
            // only the band where the S lives is turned down. Taking a band-pass away from the signal is exactly a bell cut:
            // 6 dB at 7 kHz is 2 dB at 5 kHz, 1.5 dB at 10 kHz and 0.3 dB at 14 kHz. The air stays.
            const double cut = 1 - db2lin (-essGr);
            remEssL = cut * essB1.run (0, l); remEssR = cut * essB1.run (1, r); l -= remEssL; r -= remEssR;
            act (DeEss, essGr / 9.0); meters.essDb.store ((float) essGr);
        } else act (DeEss, 0);

        // ---- HEAT: saturation at twice the sample rate
        if (sm[Heat] > 0)
        {
            const double s = sm[Heat], pre = heatPre, post = heatPost, bias = heatBias, b0 = heatB0; const int type = voice.heat;
            auto f = [=] (double x)
            {
                const double u = x * pre;
                if (type == Tube) return (std::tanh (u + bias) - b0) * post * 1.05;
                if (type == Tape) return std::tanh (u) * post;
                const double a = std::abs (u); return u / std::cbrt (1 + a * a * a) * post;
            };
            const double xl = l, xr = r;
            l = over.run (0, l, f); r = over.run (1, r, f);
            if (type == Tape) { l = tapeHi.run (0, tapeLo.run (0, l)); r = tapeHi.run (1, tapeLo.run (1, r)); }
            l = dcHp.run (0, l); r = dcHp.run (1, r);                                  // (the tube curve is lopsided: no DC)
            const double u = std::max (std::abs (xl), std::abs (xr)) * pre, depth = u > 1e-4 ? 1 - std::tanh (u) / u : 0;
            heatE = depth + hA * (heatE - depth);
            act (Heat, std::sqrt (heatE) * 2.4 * (0.4 + 0.6 * std::min (1.0, s)));
        } else act (Heat, 0);

        // ---- the sends listen to the finished dry voice; it stays in the centre
        const double dryM = 0.5 * (l + r);
        const double dk = std::abs (dryM); duckE = dk + (dk > duckE ? duA : duR) * (duckE - dk);
        double wl = 0, wr = 0;

        // WIDTH: two detuned, delayed copies, one each side
        if (sm[Width] > 0)
        {
            const double s = sm[Width], x = dblHp.run (0, dryM);
            dblL.push (x); dblR.push (x);
            lfo1 += 2 * kPi * 0.71 / sr; if (lfo1 > 2 * kPi) lfo1 -= 2 * kPi; lfo2 += 2 * kPi * 0.53 / sr; if (lfo2 > 2 * kPi) lfo2 -= 2 * kPi;
            const double dep = voice.dblCents / 7.6 * 0.001 * sr, base = voice.dblMs * 0.001 * sr;
            const double g = 0.4 * std::min (1.2, s);
            wl += g * dblL.herm (base + dep * (1.2 + std::sin (lfo1))); wr += g * dblR.herm (base * 1.37 + dep * (1.2 + std::sin (lfo2)));
            act (Width, std::min (1.0, s) * (0.25 + 0.75 * v));
        } else act (Width, 0);

        // SPACE: delay and reverb, ducked while the voice is there so they bloom in the gaps
        if (sm[Space] > 0)
        {
            const double s = sm[Space], x = sendHp.run (0, dryM);
            const double duckDb = std::min (9.0, std::max (0.0, (lin2db (duckE) + 34) * 0.42)), duck = db2lin (-duckDb);
            double sl = 0, sr2 = 0;
            if (dlyLevel > 0)
            {
                const double a = dseg[0].tick (x + dlyFb * dlyB), b = dlyFb > 0 ? dseg[1].tick (dlyA) : 0.0; dlyA = a; dlyB = b;
                // synced: ping-pong (left repeat first, then right). Slap: one repeat in the centre.
                const double g = 0.55 * dlyLevel * std::min (1.3, s);
                if (dlyFb > 0) { sl += g * a; sr2 += g * b; } else { sl += g * a * 0.8; sr2 += g * a * 0.8; }
            }
            if (voice.revSend > 0 && space >= LiveRoomSp)
            {   // a studio: quieter than the plate on purpose (a room you notice when it's gone)
                static const double level[kStudios] = { 1.55, 1.08, 1.07, 0.62, 0.55, 0.80 };       // (short rooms need more to be heard at all; long ones less)
                if (room != nullptr && roomIdx == space - LiveRoomSp)
                {
                    double pl, pr; room->run ((float) x, pl, pr);
                    const double g = 1.05 * level[space - LiveRoomSp] * voice.revSend * std::min (1.3, s);
                    sl += g * pl; sr2 += g * pr;
                }
            }
            else if (voice.revSend > 0)
            {
                pre.push (x); double pl, pr; plate.run (pre.at (preSamples), pl, pr);
                const double g = 0.55 * voice.revSend * std::min (1.3, s);
                sl += g * revLp.run (0, pl); sr2 += g * revLp.run (1, pr);
            }
            wl += sl * duck; wr += sr2 * duck;
            act (Space, std::min (1.0, s) * (0.3 + 0.7 * duck));
        } else act (Space, 0);

        l += wl; r += wr;
        if (listen == 1) { l = remEssL; r = remEssR; } else if (listen == 2) { l = remResL; r = remResR; }      // hear only what is being removed
        Lf = (float) (l / norm); Rf = (float) (r / norm);
    }
    void act (int s, double v) { actS[s] = v > actS[s] ? v + 0.9 * (actS[s] - v) : v + aRel * (actS[s] - v); }

    double sr = 48000; Voice voice; Tuner tuner; Compressor c1, c2, cp; Resonances resos; double remEssL = 0, remEssR = 0, remResL = 0, remResR = 0; int listen = 0; Ring scoreRing; int essAhead = 144; double vowelTone = -11, vowelSeen = 0, vowelA = 0, sibFc = 7000, sibFcA = 0, sibRel = -8, sibSeen = 0, sibRelA = 0; double sibE = 0, vowE = 0, zc = 0, zPrev = 0, sibA = 0, zcA = 0, sungDb = -20, sungA = 0, sungS = 0; double ploLoE = 0, ploAllE = 0, ploGr = 0, ploSlow = 0, pSlow = 0, pA = 0, pAtt = 0, pRel = 0, rideMs = 0, rideDb = 0, rideA = 0, rideS = 0; Over2 over; Plate plate; LevelMatcher matcher;
    recall::Segment dseg[2]; double dlyA = 0, dlyB = 0, dlyLevel = 0;
    Ring dryL, dryR, limL, limR, dblL, dblR, pre; int la = 96;
    nd::PeakChange peakChange;
    lps::Kernels hpK; lps::SplitN hpS[2]; std::atomic<bool> hpWant { false };   // the low cut in linear phase (outside LIVE)
    Biquad hpf, hpf2, dcHp, ploLp, sibBp, vowBp, zcHp, dynMudBp, dynHarshBp, dynMud, dynHarsh, essDet, essB1, essB2, body, mud, pres, air, airAtt, tapeLo, tapeHi, dblHp, sendHp, revLp;
    std::vector<float> tmpDry[2], tmpMix; double heatDrive = 1, heatPre = 1, heatPost = 1, heatBias = 0, heatB0 = 0;
    double envMs = 0, envA = 0, startPk = 0, startDb = -90, refDb = -90, refSeen = 0, settle = 19200, refUp = 0, refDn = 0, norm = 1;
    double gateG = 1, breathG = 1; int gateHold = 0; double essFull = 0, essHi = 0, essGr = 0, mudE = 0, harshE = 0, fullE = 0, mudGr = 0, harshGr = 0, heatE = 0, duckE = 0;
    double limMin = 1, limG = 1, limAtt = 0, limRel = 0, matchG = 1, mixG = 0, lfo1 = 0, lfo2 = 0, inPk = 0, outPk = 0, pkRel = 0, grNow = 0;
    double sm[kStages] = {}, actS[kStages] = {}; bool first = true;
    int space = 0; double preSamples = 0, dlyFb = 0, speedCoef = 0, lastSig = -1; int keyMask = 0;
    double gA = 0, gR = 0, bA = 0, dA = 0, dS = 0, eA = 0, eAtt = 0, eRel = 0, hA = 0, duA = 0, duR = 0, aRel = 0;
};
}
