// TARNISH: the sound of a medium, behind one knob. Eight stages:
// ROOM (the sound in a real room, before it is recorded) > DRIVE > NOISE > DRIFT > BAND > CRUSH > WEAR, with ECHO as a loop around
// the medium, so every repeat is recorded and played back again.
// The stages are not separate effects: one transport drives them. The speed error that bends the pitch also moves the two channels
// against each other; the hiss is on the tape, so it wobbles with the music; a dropout dulls the sound as it dips; the record's
// rumble thumps once per turn, in step with its wow. The noise is only there while the track is: a silent track gives silence.
// Everything random is a function of (take, position in the song): play the same bar twice, or bounce it, and it comes out the same.
// The signal is brought to a nominal level first (kNominalDb RMS), so the medium behaves the same at any track level.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <atomic>
#include <algorithm>
#include <juce_dsp/juce_dsp.h>
#include "LevelMatch.h"

namespace tar
{
static constexpr double kPi = 3.14159265358979323846;
static constexpr double kNominalDb = -18.0;
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }
inline double lin2db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-9)); }
inline double clamp01 (double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline double coef (double seconds, double sr) { return std::exp (-1.0 / std::max (1.0e-6, seconds * sr)); }

enum Stage { Drive, Drift, Band, Crush, Wear, Noise, Echo, Room, kStages };
enum Medium { Cassette, Reel, Vinyl, Vhs, Sampler, Phone, kMedia };
enum NoiseType { NoiseOwn, NoiseHiss, NoiseCrackle, NoiseHum50, NoiseHum60, NoiseStatic };
enum DriftMode { DriftNatural, DriftSlow, DriftFast, DriftBar, DriftHalf, DriftQuarter };
enum EchoTime { Slap, Sixteenth, Eighth, EighthDot, Quarter };
static constexpr int kStudios = 6;

// ---- randomness as a function of position: the same (stream, n) always gives the same number
inline uint32_t hash32 (uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; return (uint32_t) x; }
inline double hashU (uint64_t stream, int64_t n) { return hash32 ((uint64_t) n * 0x9E3779B97F4A7C15ULL + stream * 0xD1B54A32D192ED03ULL) * (1.0 / 4294967296.0); }   // 0 to 1
inline double white (uint64_t stream, int64_t n) { return hashU (stream, n) * 2.0 - 1.0; }
inline double vnoise (uint64_t stream, double t)                      // smooth noise, -1 to 1, about one new value per unit of t
{
    const double fl = std::floor (t); const int64_t i = (int64_t) fl; double f = t - fl; f = f * f * (3 - 2 * f);
    const double a = hashU (stream, i), b = hashU (stream, i + 1); return (a + (b - a) * f) * 2 - 1;
}

// ---- what a medium is. Every number is "at stage = 1" (the knob and the preset scale the stages from 0 to 1.5).
struct MediumDef
{
    const char* name;
    double preHz, preDb, driveDb; int shape;                  // DRIVE: what is lifted before the saturation (so it saturates first), how hard, which curve (0 tape, 1 groove, 2 converter)
    double wowHz, wowPct, flutHz, flutPct, randPct, azimuth;  // DRIFT: speed error in % peak; azimuth = samples (at 48 kHz) the channels move against each other
    double hp, lp; int lpOrder; double bumpHz, bumpDb, midHz, midDb, width, monoBassHz;   // BAND
    double rate, bits; bool mulaw;                            // CRUSH
    double dropRate, dropDb, dropMs, dropSolo, hfLoss, wanderDb;   // WEAR: dropouts per second, depth, length, share that hit one channel only, dulling, slow level wander
    double hiss, hissTilt, modNoise, crackle, rumble, hum, humHz, buzz;   // NOISE: levels in dB against the programme (0 = none)
};
static const MediumDef kMediaDefs[kMedia] = {
    { "CASSETTE", 4000, 6, 9, 0,    0.55, 0.35, 9, 0.18, 0.20, 1.5,     40, 11000, 4, 90, 2.5, 0, 0, 0.85, 0,       18000, 12, false,   0.35, 9, 70, 0.6, 0.7, 1.2,    -50, 0.6, 0.5, 0, 0, -74, 50, 0 },
    { "REEL",     6000, 4, 7, 0,    0.35, 0.08, 12, 0.06, 0.05, 0.3,    25, 19000, 2, 60, 1.8, 0, 0, 1.0, 0,        18000, 12, false,   0.05, 3, 30, 0.3, 0.5, 0.3,    -61, 0.4, 0.6, 0, 0, -80, 50, 0 },
    { "VINYL",    5000, 5, 5, 1,    0.556, 0.12, 0, 0, 0.03, 0,         35, 14000, 2, 0, 0, 3000, -1, 0.9, 150,     18000, 12, false,   0.10, 4, 15, 1.0, 0.3, 0.4,    -60, 0.0, 0.0, -27, -42, -68, 50, 0 },
    { "VHS",      3000, 7, 10, 0,   0.9, 0.30, 7, 0.25, 0.35, 1.0,      70, 7500, 4, 120, 2, 0, 0, 0.6, 0,          18000, 12, false,   0.60, 12, 40, 0.2, 0.8, 1.5,   -45, -0.3, 0.6, 0, 0, -66, 60, -52 },
    { "SAMPLER",  0, 0, 6, 2,       0, 0, 0, 0, 0, 0,                   20, 12500, 4, 0, 0, 0, 0, 1.0, 0,           26040, 12, false,   0, 0, 0, 0, 0, 0,              -68, 0.0, 0.0, 0, 0, 0, 50, 0 },
    { "PHONE",    2000, 3, 8, 2,    0, 0, 0, 0, 0, 0,                   300, 3400, 4, 0, 0, 1800, 4, 0.0, 0,        8000, 8, true,      0.25, 30, 25, 0, 0, 0.5,       -47, -0.2, 0.3, 0, 0, -64, 50, 0 } };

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

struct Meters
{
    std::atomic<float> act[kStages], in { 0 }, out { 0 }, level { 0 }, speed { 0 }, drop { 0 }, matchDb { 0 }, satDb { 0 };
    Meters() { for (auto& a : act) a = 0; }
};

struct Control                                   // what the processor hands the engine each block
{
    double amount = 0, stage[kStages] = {}, bpm = 120;
    int medium = Cassette, noise = NoiseOwn, drift = DriftNatural, echo = Slap, take = 0, listen = 0;
    bool match = true, hasPos = false; int64_t pos = 0;      // pos: the song position of the block's first sample, when the host is playing
};

struct Engine
{
    Meters meters; Convolver* room = nullptr; int roomIdx = -1;
    static constexpr int kTick = 16;                          // control rate: every 16 samples, counted from the song position (so block sizes don't matter)

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate; dry[0].assign ((size_t) maxBlock, 0.0f); dry[1] = dry[0]; wet[0] = dry[0]; wet[1] = dry[0];
        for (auto& r : wob) r.init ((int) (0.08 * sr)); for (auto& r : ech) r.init ((int) (2.3 * sr));
        matcher.prepare (sr); reset();
    }
    void reset()
    {
        for (auto& r : wob) r.clear(); for (auto& r : ech) r.clear(); over.reset(); matcher.reset(); if (room) room->clear();
        for (auto* f : { &pre, &de, &dc, &hpF, &bumpF, &midF, &lp1, &lp2, &sideHp, &hissHp, &hissLp, &popBp, &rumLp, &buzzBp, &eHp, &eLp }) f->reset();
        ref = nominal * nominal; seen = 0; quiet = (int64_t) 1 << 40; gate = 0; gateUp = 1 - std::exp (-1 / (0.004 * sr)); gateDn = 1 - std::exp (-1 / (0.3 * sr)); gateDnFast = 1 - std::exp (-1 / (0.05 * sr)); g = gT = 1; eSum = 0; for (auto& s : st) s = 0; w = 0; mg = 1; clock = 0; first = true;
        held[0] = held[1] = 0; phase = 1; eRet[0] = eRet[1] = 0; gw[0] = gw[1] = gwT[0] = gwT[1] = 1; dCur[0] = dCur[1] = dT[0] = dT[1] = 4; dPrev = 4; envIn = envOut = envFast = envEcho = 0; tEcho = tEchoT = 0.11 * sr;
        dc.hp (sr, 8); popBp.bp (sr, 2600, 1.1); rumLp.lp (sr, 28, 0.6); buzzBp.bp (sr, 2100, 0.8); eHp.hp (sr, 160); eLp.lp (sr, 6000); hissHp.hp (sr, 2200, 0.6); hissLp.lp (sr, 900, 0.6);
    }
    int latency() const { return 0; }

    void process (float* L, float* R, int n, const Control& ctl)
    {
        std::copy (L, L + n, dry[0].begin()); std::copy (R, R + n, dry[1].begin());
        if (ctl.hasPos) clock = ctl.pos;
        double peakIn = 0, peakOut = 0;
        const bool off = ctl.amount <= 0 && w < 1.0e-4;
        if (off) { w = 0; for (int i = 0; i < n; ++i) peakIn = std::max (peakIn, (double) std::abs (L[i])); clock += n; meters.in = meters.out = (float) peakIn; for (auto& a : meters.act) a = 0; meters.level = 0; return; }
        const MediumDef& M = kMediaDefs[std::clamp (ctl.medium, 0, (int) kMedia - 1)];
        const double wT = clamp01 (ctl.amount / 0.02), aW = 1 - coef (0.01, sr), aG = 1 - coef (0.004, sr), aM = 1 - coef (0.3, sr);
        const double mgT = ctl.listen ? 1.0 : (ctl.match ? db2lin (matcher.getGainDb()) : 1.0);
        const uint64_t sd = (uint64_t) ctl.take * 1000u + 17u;

        for (int i = 0; i < n; ++i, ++clock)
        {
            if (first || (clock & (kTick - 1)) == 0) { control (ctl, M); first = false; }
            const double inL = L[i], inR = R[i]; peakIn = std::max (peakIn, std::abs (inL));
            eSum += inL * inL + inR * inR;
            double x[2] = { inL * g, inR * g }, m[2];
            envFast += (std::abs (x[0]) > envFast ? 0.02 : 0.0006) * (std::abs (x[0]) - envFast);

            // the medium's own noise is only there while the track is: nothing may reach the host from a silent track
            {
                const double pk = std::max (std::abs (inL), std::abs (inR));
                if (pk > kGateAbs && pk * g > nominal * kGateRel) quiet = 0; else if (quiet < (int64_t) 1 << 40) ++quiet;
                const bool open = (double) quiet < (ctl.hasPos ? 2.5 : 0.15) * sr;       // (the song is running: short gaps keep their hiss)
                gate += (open ? gateUp : (ctl.hasPos ? gateDn : gateDnFast)) * ((open ? 1.0 : 0.0) - gate);
                if (! open && gate < 1.0e-4) gate = 0;
            }

            double rl = 0, rr = 0;
            if (roomOn) { room->run ((float) (0.5 * (x[0] + x[1])), rl, rr); rl *= kRoom; rr *= kRoom; }

            // the noise the medium adds (written here, so it goes through the rest of the medium with the music)
            double nz[2] = { 0, 0 };
            if (noiseOn && gate > 0)
            {
                const double w0 = white (sd + 1, clock), w1 = white (sd + 2, clock);
                if (hissA > 0)
                {
                    const double mod = 1 + modN * envFast * 2.5;                 // modulation noise: tape hisses more under a loud signal
                    nz[0] += hissA * mod * (hissFlat * w0 + hissHi * hissHp.run (0, w0) + hissLo * hissLp.run (0, w0));
                    nz[1] += hissA * mod * (hissFlat * w1 + hissHi * hissHp.run (1, w1) + hissLo * hissLp.run (1, w1));
                }
                if (popA > 0)
                {   // dust: mostly small ticks, a few loud pops; a tick is the groove wall moving, so it is rarely the same in both channels
                    double i0 = 0, i1 = 0;
                    if (hashU (sd + 3, clock) < popP) { const double a = std::pow (hashU (sd + 4, clock), 5.0) * popA, pan = hashU (sd + 5, clock); i0 = a * (pan < 0.5 ? 1 : pan * 2 - 1.5); i1 = a * (pan < 0.5 ? 0.5 - pan * 2 : 1); }
                    nz[0] += popBp.run (0, i0); nz[1] += popBp.run (1, i1);
                }
                if (rumA > 0) { const double r = rumLp.run (0, w0) * rumA * (1 + 2 * rotPulse); nz[0] += r; nz[1] += r * 0.8; }
                if (humA > 0) { const double ph = 2 * kPi * humHz * ((double) clock / sr); const double h = humA * (std::sin (ph) + 0.35 * std::sin (2 * ph) + 0.5 * std::sin (3 * ph)); nz[0] += h; nz[1] += h; }
                if (buzzA > 0) { double fr = 59.94 * ((double) clock / sr); fr -= std::floor (fr); const double b = buzzBp.run (0, fr < 0.015 ? 1.0 : 0.0) * buzzA; nz[0] += b; nz[1] += b; }
                if (statA > 0) { const double e = std::max (0.0, vnoise (sd + 6, (double) clock / sr * 35)); nz[0] += statA * e * e * e * w0; nz[1] += statA * e * e * e * w1; }
                nz[0] *= gate; nz[1] *= gate;
            }

            for (int c = 0; c < 2; ++c)
            {
                double v = x[c] + (c == 0 ? rl : rr) + eRet[c];
                if (driveOn)
                {
                    const double a0 = std::abs (v);
                    v = pre.run (c, v);
                    v = over.run (c, v, [this] (double s) { return s + driveBl * (shaper (s * dIn) * dOut - s); });
                    v = dc.run (c, de.run (c, v));
                    if (c == 0) { envIn += 0.002 * (a0 - envIn); envOut += 0.002 * (std::abs (v) - envOut); }
                }
                v += nz[c];
                wob[c].push (v);
                if (driftOn) { dCur[c] += dStep[c]; v += driftBl * (wob[c].sinc (std::max (4.0, dCur[c])) - v); }
                if (bandOn)
                {
                    double f = hpF.run (c, v); if (bumpOn) f = bumpF.run (c, f); if (midOn) f = midF.run (c, f);
                    f = lp1.run (c, f); if (lp4) f = lp2.run (c, f);
                    v += bandBl * (f - v);
                }
                m[c] = v;
            }
            if (bandOn && (widthK < 0.999 || monoBass))
            {   // narrower, as the medium is; a record's bass is cut in the middle
                const double mid = 0.5 * (m[0] + m[1]); double side = 0.5 * (m[0] - m[1]);
                if (monoBass) side += bandBl * (sideHp.run (0, side) - side);
                side *= widthK; m[0] = mid + side; m[1] = mid - side;
            }
            if (crushOn)
            {   // the converter: it holds each sample until the next one is due, and has only so many steps
                phase += rateRatio; const bool take = phase >= 1; if (take) phase -= 1;
                for (int c = 0; c < 2; ++c) { if (take) held[c] = quant (m[c]); m[c] = held[c]; }
            }
            for (int c = 0; c < 2; ++c)
            {
                gw[c] += aG * (gwT[c] - gw[c]); m[c] *= gw[c];
                ech[c].push (m[c]);
            }
            if (echoOn)
            {
                tEcho += 0.0004 * (tEchoT - tEcho);
                for (int c = 0; c < 2; ++c) eRet[c] = fb * eLp.run (c, eHp.run (c, ech[c].at (tEcho)));
                envEcho += 0.001 * (std::abs (eRet[0]) - envEcho);
            }
            else eRet[0] = eRet[1] = 0;

            w += aW * (wT - w); mg += aM * (mgT - mg);
            const double oL = m[0] / g, oR = m[1] / g;
            double yL = inL + w * (oL - inL), yR = inR + w * (oR - inR);
            wet[0][(size_t) i] = (float) yL; wet[1][(size_t) i] = (float) yR;      // (the level is matched on this, before its own gain)
            if (ctl.listen) { yL -= inL; yR -= inR; }                 // only what TARNISH adds or changes
            else { const double k = 1 + w * (mg - 1); yL *= k; yR *= k; }
            L[i] = (float) yL; R[i] = (float) yR; peakOut = std::max (peakOut, std::abs (yL));
        }
        if (! ctl.listen && seen > 0.3 * sr) matcher.analyse (dry[0].data(), dry[1].data(), wet[0].data(), wet[1].data(), n);
        meters.in = (float) peakIn; meters.out = (float) peakOut; meters.matchDb = matcher.getGainDb();
    }

private:
    double shaper (double v) const
    {
        switch (shape)
        {
            case 1:  { const double a = v + 0.22 * v * v; return std::tanh (a); }                                           // a groove: uneven, so the harmonics are even
            case 2:  { const double a = std::abs (v); const double a2 = a * a, a6 = a2 * a2 * a2; return v / std::pow (1 + a6, 1.0 / 6.0); }   // a converter: clean, then a hard ceiling
            default: return std::tanh (v);                                                                                  // tape
        }
    }
    double quant (double v) const
    {
        v = std::clamp (v, -2.0, 2.0);
        if (muLaw > 0)
        {   // the telephone's companding: fine steps for quiet sounds, coarse ones for loud
            const double a = std::min (1.0, std::abs (v)), comp = std::log1p (255 * a) / std::log (256.0), q = std::round (comp * qSteps) / qSteps;
            const double ex = (std::pow (256.0, q) - 1) / 255.0; return (v < 0 ? -ex : ex);
        }
        return std::round (v * qSteps) / qSteps;
    }

    // everything that moves slowly, worked out from the song position
    void control (const Control& ctl, const MediumDef& M)
    {
        const double t = (double) clock / sr, sm = 1 - coef (0.03, sr / kTick);
        for (int s = 0; s < kStages; ++s) { st[s] += sm * (ctl.stage[s] - st[s]); if (st[s] < 1.0e-5 && ctl.stage[s] <= 0) st[s] = 0; }
        const uint64_t sd = (uint64_t) ctl.take * 1000u + 101u;

        {   // the working level: the programme's long-term level, measured while there is sound
            const double e = eSum / (2.0 * kTick); eSum = 0;
            if (e > std::max (1.0e-10, seen > 0.5 * sr ? ref * 1.0e-3 : 0.0))
            {   // (quick to follow when the music gets much louder, slow otherwise; silence is not counted)
                seen += kTick; const double slow = std::max (kTick / seen, 1 - std::exp (-kTick / (3.0 * sr)));     // (an exact average at first)
                ref += (e > ref * 8 ? std::max (slow, 1 - std::exp (-kTick / (0.08 * sr))) : slow) * (e - ref);
            }
            gT = std::clamp (nominal / std::sqrt (ref), 0.01, 100.0); g += (1 - coef (gT > g ? 0.4 : 0.02, sr / kTick)) * (gT - g);      // (up slowly: the first few samples of a note say little)
        }

        // DRIVE
        driveOn = st[Drive] > 0;
        if (driveOn)
        {
            const double s = st[Drive], d = db2lin (M.driveDb * s);
            shape = M.shape; dIn = d * kShape; dOut = 1.0 / (kShape * std::pow (d, 0.75)); driveBl = clamp01 (s * 5);
            if (M.preDb > 0) { pre.shelf (sr, M.preHz, M.preDb * std::min (1.0, s), true); de.shelf (sr, M.preHz, -M.preDb * std::min (1.0, s), true); }
            else { pre.set (1, 0, 0, 1, 0, 0); de.set (1, 0, 0, 1, 0, 0); }
        }

        // DRIFT: one transport. The delay is the integral of the speed error.
        driftOn = st[Drift] > 0;
        double speedNow = 0;
        if (driftOn)
        {
            const double s = st[Drift];
            // a medium with no transport still gets a gentle generic wobble when DRIFT is brought in by hand
            const double wowPct = M.wowPct > 0 ? M.wowPct : 0.15, flutPct = M.wowPct > 0 ? M.flutPct : 0.05, randPct = M.wowPct > 0 ? M.randPct : 0.08, flutHz = M.flutHz > 0 ? M.flutHz : 8;
            double fw = M.wowHz > 0 ? M.wowHz : 0.5;
            switch (ctl.drift) { case DriftSlow: fw *= 0.5; break; case DriftFast: fw *= 2; break; case DriftBar: fw = ctl.bpm / 240; break; case DriftHalf: fw = ctl.bpm / 120; break; case DriftQuarter: fw = ctl.bpm / 60; break; default: break; }
            const double aw = wowPct / 100 / (2 * kPi * fw), af = flutPct / 100 / (2 * kPi * flutHz), ar = randPct / 100 * 0.25;
            const double ph = 2 * kPi * fw * t + (double) (ctl.take % 16) * 0.7;
            const double mod = aw * (std::sin (ph) + 0.35 * std::sin (2.03 * ph + 1.3))
                             + af * std::sin (2 * kPi * flutHz * t) * (0.6 + 0.4 * vnoise (sd + 1, t * 3))
                             + ar * (vnoise (sd + 2, t * 1.3) + 0.4 * vnoise (sd + 3, t * 4.1));
            const double peak = aw * 1.35 + af + ar * 1.4;
            const double d = 4 + s * (peak + mod) * sr;
            const double az = s * M.azimuth * (sr / 48000.0) * vnoise (sd + 4, t * 0.9);
            dT[0] = d; dT[1] = d + az; driftBl = clamp01 (s * 50);
            if (dCur[0] < 4.5 && dPrev <= 4) { dCur[0] = dT[0]; dCur[1] = dT[1]; }             // (just switched on)
            for (int c = 0; c < 2; ++c) dStep[c] = (dT[c] - dCur[c]) / kTick;
            speedNow = (d - dPrev) / kTick; dPrev = d;                                          // speed error as a ratio
            { double r = fw * t + (double) (ctl.take % 16) * 0.7 / (2 * kPi); r -= std::floor (r); rotPulse = std::pow (std::max (0.0, std::cos (2 * kPi * r)), 12.0); }
        }
        else { dPrev = 4; dCur[0] = dCur[1] = 4; rotPulse = 0; }

        // WEAR: dropouts, a level that wanders, channels that drift apart
        double dropEnv[2] = { 0, 0 }, dropMax = 0;
        if (st[Wear] > 0)
        {
            const double s = st[Wear], slot = 0.2;
            const double rate = M.dropRate > 0 ? M.dropRate : 0.15, depth = M.dropRate > 0 ? M.dropDb : 6, len = (M.dropRate > 0 ? M.dropMs : 40) / 1000.0, solo = M.dropSolo, wander = M.dropRate > 0 ? M.wanderDb : 0.6;
            const int64_t k0 = (int64_t) std::floor (t / slot);
            for (int64_t k = k0 - 1; k <= k0; ++k)
            {
                if (hashU (sd + 10, k) >= std::min (0.9, rate * slot * s)) continue;
                const double start = (double) k * slot + hashU (sd + 11, k) * slot, dur = std::min (slot, len * (0.5 + 1.5 * hashU (sd + 12, k)));
                const double x = (t - start) / dur; if (x <= 0 || x >= 1) continue;
                const double env = 0.5 - 0.5 * std::cos (2 * kPi * x), dB = depth * (0.3 + 0.7 * hashU (sd + 13, k)) * std::min (1.5, s) * env;
                const bool one = hashU (sd + 14, k) < solo; const int which = hashU (sd + 15, k) < 0.5 ? 0 : 1;
                for (int c = 0; c < 2; ++c) if (! one || c == which) dropEnv[c] = std::max (dropEnv[c], dB);
            }
            dropMax = std::max (dropEnv[0], dropEnv[1]);
            const double wd = wander * std::min (1.5, s) * (0.7 * vnoise (sd + 16, t * 0.7) + 0.3 * vnoise (sd + 17, t * 2.3)) - wander * 0.3 * std::min (1.5, s);
            const double im = wander * 0.4 * std::min (1.5, s) * vnoise (sd + 18, t * 0.3);
            gwT[0] = db2lin (wd + im - dropEnv[0]); gwT[1] = db2lin (wd - im - dropEnv[1]);
        }
        else gwT[0] = gwT[1] = 1;

        // BAND
        bandOn = st[Band] > 0;
        if (bandOn)
        {
            const double s = st[Band], s1 = std::min (1.0, s);
            const double dull = std::pow (2.0, -dropMax / 6.0 * M.hfLoss);                       // a dropout is the tape leaving the head: the top goes first
            const double lpHz = std::max (400.0, 20000.0 * std::pow (M.lp / 20000.0, s) * dull), hpHz = 10.0 * std::pow (M.hp / 10.0, std::min (1.3, s));
            hpF.hp (sr, hpHz); lp4 = M.lpOrder == 4;
            if (lp4) { lp1.lp (sr, lpHz, 0.541); lp2.lp (sr, lpHz, 1.307); } else lp1.lp (sr, lpHz);
            bumpOn = M.bumpDb != 0; if (bumpOn) bumpF.bell (sr, M.bumpHz, M.bumpDb * s1, 0.9);
            midOn = M.midDb != 0; if (midOn) midF.bell (sr, M.midHz, M.midDb * s1, 0.8);
            widthK = 1 + (M.width - 1) * s1; monoBass = M.monoBassHz > 0; if (monoBass) sideHp.hp (sr, M.monoBassHz);
            bandBl = clamp01 (s * 20);
        }

        // CRUSH
        crushOn = st[Crush] > 0;
        if (crushOn)
        {
            const double s = st[Crush];
            rateRatio = std::min (1.0, std::pow (std::min (1.0, M.rate / sr), s));
            const double bits = std::max (3.0, 24 + (M.bits - 24) * s); qSteps = std::pow (2.0, bits - 1); muLaw = M.mulaw ? 1 : 0;
            if (M.mulaw) qSteps = std::pow (2.0, std::max (3.0, 16 + (M.bits - 16) * s) - 1);
        }

        // NOISE (levels against the nominal programme level)
        noiseOn = st[Noise] > 0;
        if (noiseOn)
        {
            const double s = st[Noise], amp = nominal * std::min (1.5, s) * (s < 0.1 ? s * 10 : 1.0);
            double hiss = M.hiss, tilt = M.hissTilt, crackle = M.crackle, rumble = M.rumble, hum = M.hum, buzz = M.buzz, stat = 0; humHz = M.humHz; modN = M.modNoise;
            switch (ctl.noise)
            {
                case NoiseHiss:    hiss = -50; tilt = 0.6; crackle = rumble = hum = buzz = 0; break;
                case NoiseCrackle: hiss = -62; tilt = 0; crackle = -27; rumble = -42; hum = buzz = 0; modN = 0; break;
                case NoiseHum50:   hiss = -64; hum = -44; humHz = 50; crackle = rumble = buzz = 0; break;
                case NoiseHum60:   hiss = -64; hum = -44; humHz = 60; crackle = rumble = buzz = 0; break;
                case NoiseStatic:  hiss = -56; tilt = 0.3; stat = -30; crackle = rumble = hum = buzz = 0; break;
                default: break;
            }
            auto lv = [amp] (double dB) { return dB < 0 ? amp * db2lin (dB) * 1.7 : 0.0; };        // (1.7: white noise of peak 1 has an RMS of 0.58)
            hissA = lv (hiss); hissHi = std::max (0.0, tilt) * 1.6; hissLo = std::max (0.0, -tilt) * 5; hissFlat = 1 - std::abs (tilt) * 0.7;
            popA = crackle < 0 ? amp * db2lin (crackle) * 60 : 0; popP = (6 + 10 * std::min (1.5, s)) / sr;
            rumA = rumble < 0 ? amp * db2lin (rumble) * 40 : 0; humA = hum < 0 ? amp * db2lin (hum) * 1.2 : 0; buzzA = buzz < 0 ? amp * db2lin (buzz) * 14 : 0; statA = lv (stat) * 3;
        }

        // ECHO: the loop around the medium
        echoOn = st[Echo] > 0;
        if (echoOn)
        {
            static const double beats[] = { 0, 0.25, 0.5, 0.75, 1.0 };
            tEchoT = std::clamp (ctl.echo == Slap ? 0.11 * sr : 60.0 / std::max (30.0, ctl.bpm) * beats[std::clamp (ctl.echo, 0, 4)] * sr, 0.02 * sr, 2.0 * sr);
            fb = std::min (0.55, 0.42 * st[Echo]);
        }

        // ROOM
        roomOn = st[Room] > 0 && room != nullptr;
        if (roomOn) { static const double level[kStudios] = { 1.55, 1.08, 1.07, 0.62, 0.55, 0.80 }; kRoom = 0.55 * level[std::clamp (roomIdx, 0, kStudios - 1)] * std::min (1.5, st[Room]); }

        // what the coin shows: how hard each stage is working right now
        const double lvl = clamp01 (envFast / (nominal * 2.5)), comp = driveOn ? clamp01 (1 - envOut / std::max (1.0e-6, envIn * std::pow (db2lin (M.driveDb * st[Drive]), 0.25))) : 0;
        const double speedN = clamp01 (std::abs (speedNow) * 250), dropN = clamp01 (dropMax / 9.0);
        auto set = [this] (int s, double v) { meters.act[s] = (float) clamp01 (v); };
        set (Drive, st[Drive] * (0.55 + 0.5 * lvl + 1.2 * comp)); set (Drift, st[Drift] * (0.6 + 0.5 * speedN)); set (Band, st[Band] * 0.85);
        set (Crush, st[Crush] * (0.75 + 0.25 * lvl)); set (Wear, st[Wear] * (0.55 + 0.6 * dropN)); set (Noise, st[Noise] * (0.65 + 0.35 * (1 - lvl)));
        set (Echo, st[Echo] * (0.55 + 0.45 * clamp01 (envEcho / (nominal * 0.5)))); set (Room, roomOn ? st[Room] * (0.65 + 0.35 * (1 - lvl)) : 0.0);
        meters.level = (float) lvl; meters.speed = (float) (speedNow * 100); meters.drop = (float) dropN; meters.satDb = (float) lin2db (std::max (1.0e-6, envOut) / std::max (1.0e-6, envIn));
    }

    static constexpr double kGateAbs = 3.2e-4, kGateRel = 0.003;   // "the track is playing": above -70 dBFS, and within 50 dB of its working level
    int64_t quiet = 0; double gate = 0, gateUp = 0, gateDn = 0, gateDnFast = 0;
    static constexpr double kShape = 1.25;                     // where the nominal level sits on the saturation curve
    const double nominal = db2lin (kNominalDb);
    double sr = 48000, ref = 0.0158, seen = 0, g = 1, gT = 1, eSum = 0, st[kStages] = {}, w = 0, mg = 1; int64_t clock = 0; bool first = true;
    std::vector<float> dry[2], wet[2]; Ring wob[2], ech[2]; Over2 over; LevelMatcher matcher;
    Biquad pre, de, dc, hpF, bumpF, midF, lp1, lp2, sideHp, hissHp, hissLp, popBp, rumLp, buzzBp, eHp, eLp;
    bool driveOn = false, driftOn = false, bandOn = false, crushOn = false, noiseOn = false, echoOn = false, roomOn = false, bumpOn = false, midOn = false, lp4 = false, monoBass = false;
    int shape = 0, muLaw = 0; double dIn = 1, dOut = 1, driveBl = 0, driftBl = 0, bandBl = 0, widthK = 1, rateRatio = 1, qSteps = 32768, phase = 1, held[2] = {};
    double dCur[2] = { 4, 4 }, dT[2] = { 4, 4 }, dStep[2] = {}, dPrev = 4, rotPulse = 0, gw[2] = { 1, 1 }, gwT[2] = { 1, 1 }, eRet[2] = {}, tEcho = 5000, tEchoT = 5000, fb = 0, kRoom = 0;
    double hissA = 0, hissHi = 0, hissLo = 0, hissFlat = 1, modN = 0, popA = 0, popP = 0, rumA = 0, humA = 0, humHz = 50, buzzA = 0, statA = 0, envIn = 0, envOut = 0, envFast = 0, envEcho = 0;
};
}
