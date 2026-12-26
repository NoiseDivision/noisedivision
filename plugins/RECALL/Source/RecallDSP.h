// RECALL delay engine. Header-only, no JUCE: the tests build it on its own.
//
// Structure: each channel has two delay segments in series, A then B, and the loop closes from B back into A.
// Repeat 1 leaves A, repeat 2 leaves B, repeat 3 leaves A again, and so on. That one shape gives:
//   swing    A a little longer, B a little shorter (the pair still adds up to two beats of the delay)
//   accent   the odd and the even repeats at different levels
//   ping-pong  odd repeats left, even repeats right
// Every pass through a segment goes through the style's machine once, so repeats age pass by pass.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cstring>
#include <atomic>

namespace recall
{
static constexpr double kPi = 3.14159265358979323846;
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }
inline double lin2db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }
inline double clampd (double x, double a, double b) { return x < a ? a : (x > b ? b : x); }
inline double coef (double seconds, double sr) { return std::exp (-1.0 / std::max (1.0e-6, seconds * sr)); }

inline uint32_t hash32 (uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; return (uint32_t) x; }
struct Rng { uint64_t s = 0x9E3779B97F4A7C15ULL; double next() { s += 0x9E3779B97F4A7C15ULL; return hash32 (s) * (2.0 / 4294967296.0) - 1.0; } };

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; bool on = false;      // off: the sound passes untouched, at no cost
    void reset() { z1 = z2 = 0; }
    inline double tick (double x) { if (! on) return x; const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; on = true; }
    static double w (double f, double sr) { return 2.0 * kPi * clampd (f, 5.0, sr * 0.49) / sr; }
    void lowpass (double f, double q, double sr)  { const double w0 = w (f, sr), c = std::cos (w0), al = std::sin (w0) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double f, double q, double sr) { const double w0 = w (f, sr), c = std::cos (w0), al = std::sin (w0) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void bandpass (double f, double q, double sr) { const double w0 = w (f, sr), c = std::cos (w0), al = std::sin (w0) / (2 * q); set (al, 0, -al, 1 + al, -2 * c, 1 - al); }
    void peak (double f, double q, double db, double sr)
    { const double A = std::pow (10.0, db / 40.0), w0 = w (f, sr), c = std::cos (w0), al = std::sin (w0) / (2 * q); set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void allpass (double f, double q, double sr)  { const double w0 = w (f, sr), c = std::cos (w0), al = std::sin (w0) / (2 * q); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void flat() { b0 = 1; b1 = b2 = a1 = a2 = 0; z1 = z2 = 0; on = false; }
};

// Runs a curve at twice the sample rate, so the harmonics it makes above the top of the band are filtered away instead of folding back.
// One linear-phase half-band filter going up and one coming down: 15 samples late at the plugin's rate (the delay time makes up for it).
struct Over2
{
    static constexpr int kTaps = 31, kLate = 15;
    double h[kTaps] = {}, xh[16] = {}, vh[32] = {}; int px = 0, pv = 0;
    Over2()
    {
        double sum = 0;
        for (int i = 0; i < kTaps; ++i) { const int k = i - kTaps / 2; const double sinc = k == 0 ? 0.5 : std::sin (kPi * k * 0.5) / (kPi * k); const double w = 0.42 - 0.5 * std::cos (2 * kPi * i / (kTaps - 1)) + 0.08 * std::cos (4 * kPi * i / (kTaps - 1)); h[i] = sinc * w; sum += h[i]; }
        for (auto& v : h) v /= sum;
    }
    void reset() { for (auto& v : xh) v = 0; for (auto& v : vh) v = 0; px = pv = 0; }
    // A half-band filter has only its even taps and the middle one, and going up every second sample is zero: 34 multiplications a sample instead of 124.
    template <class F> inline double run (double x, F&& curve)
    {
        px = (px + 1) & 15; xh[px] = 2.0 * x;
        double a = 0; for (int j = 0; j < 16; ++j) a += h[2 * j] * xh[(px - j) & 15];           // the high-rate sample that falls on an input sample
        const double b = h[15] * xh[(px - 7) & 15];                                              // and the one in between
        pv = (pv + 1) & 31; vh[pv] = curve (a); pv = (pv + 1) & 31; vh[pv] = curve (b);
        double y = h[15] * vh[(pv - 15) & 31]; for (int j = 0; j < 16; ++j) y += h[2 * j] * vh[(pv - 2 * j) & 31];
        return y;
    }
};

struct OnePole { double a = 0, z = 0; void set (double f, double sr) { a = std::exp (-2.0 * kPi * clampd (f, 1.0, sr * 0.49) / sr); } inline double lp (double x) { z = x + a * (z - x); return z; } void reset() { z = 0; } };

struct Line                                        // a delay line read at a fractional distance (4-point Hermite)
{
    std::vector<float> buf; int mask = 0, w = 0;
    void prepare (int minSamples) { int n = 1; while (n < minSamples + 8) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void write (double x) { buf[(size_t) w] = (float) x; w = (w + 1) & mask; }
    inline double read (double delay) const        // delay in samples, measured back from the next write position
    {
        delay = clampd (delay, 2.0, (double) mask - 4.0);
        const double pos = (double) w - delay; const double fl = std::floor (pos); const double t = pos - fl; const int i = (int) fl;
        const double xm = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)], x1 = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
        const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }
};

// ---------------------------------------------------------------------------------------------------- styles
enum Style { kClean = 0, kStudio, kLoop, kBucket, kEnsemble, kRack, kDust, kDiffuse, kStyles };
static const char* const kStyleNames[kStyles] = { "CLEAN", "STUDIO", "LOOP", "BUCKET", "ENSEMBLE", "RACK", "DUST", "DIFFUSE" };

enum Clock { kNoClock = 0, kChipClock, kRackClock, kFixedClock };

struct StyleDef
{
    double lowCut;        // Hz, playback high-pass (12 dB/oct)
    double highCut;       // Hz, the machine's top (see clock for the clocked ones)
    double highQ;
    double softTop;       // Hz, an extra gentle 6 dB/oct roll-off (0 = none)
    double bumpHz, bumpDb;// head bump
    double drive;         // saturation: tanh(drive*x)/drive, 0 = none, -1 = clean with a soft limiter near full scale, -2 = a converter: clean, then a hard ceiling
    double asym;          // even-harmonic share of the saturation
    double wowPct, wowHz; // slow speed drift, peak pitch deviation in percent
    double flutPct, flutHz;
    double noiseDb;       // hiss per pass, dBFS RMS
    int    clock;         // how the machine samples
    double stages;        // chip clock: stages per chip
    double chipSpan;      // chip clock: seconds one chip covers before another is chained
    double fixedRate;     // fixed clock: Hz
    int    bits;          // 0 = no quantising
    bool   compander;     // 2:1 in, 1:2 out with their own detectors
    double glide;         // seconds for a time change to settle as a pitch slide; 0 = crossfade without pitch
    double chorusPct, chorusHz;
    bool   diffuse;
};

static const StyleDef kStyleDefs[kStyles] = {
//  lowCut highCut  Q   softTop bumpHz bumpDb drive asym  wow%  wowHz flut% flutHz noise  clock       stages chipSpan fixed bits comp  glide chor% chorHz diffuse
  {  10,  21000, 0.707,     0,    0,   0,    0,   0,    0,    0,    0,    0,   -200, kNoClock,       0,   0,      0,    0, false, 0.0,  0,    0,   false },  // CLEAN
  {  32,  19000, 0.70,      0,   70,  1.5,  2.6, 0.05, 0.04, 0.55, 0.03, 10.5,  -70, kNoClock,       0,   0,      0,    0, false, 0.12, 0,    0,   false },  // STUDIO: a fast reel, for slap and doubling
  {  70,   6800, 0.60,  11000,  120,  3.5,  4.0, 0.10, 0.20, 0.80, 0.10,  7.0,  -58, kNoClock,       0,   0,      0,    0, false, 0.30, 0,    0,   false },  // LOOP: a slow tape loop, dark and wobbly
  {  45,   4200, 0.80,      0,    0,   0,   1.8, 0.20, 0,    0,    0,     0,    -66, kChipClock,  4096, 0.22,     0,    0, true,  0.02, 0,    0,   false },  // BUCKET: long dark analogue chips
  {  40,  10800, 0.75,      0,    0,   0,   1.2, 0.15, 0,    0,    0,     0,    -78, kChipClock,  1024, 0.020,    0,    0, true,  0.02, 0.35, 0.5, false },  // ENSEMBLE: short bright chips with their own chorus
  {  20,  16000, 1.00,      0,    0,   0,  -1.0, 0,    0,    0,    0,     0,    -80, kRackClock,     0,   0,      0,   12, false, 0.04, 0,    0,   false },  // RACK: early 12-bit rack unit, halves its top on the long ranges
  {  30,  11000, 0.90,      0,    0,   0,  -2.0, 0,    0,    0,    0,     0,    -72, kFixedClock,    0,   0,  26040,   12, false, 0.03, 0,    0,   false },  // DUST: an early 12-bit sampler at 26 kHz (the recipe of TARNISH's SAMPLER); AGE takes it down to 8 bits and 13 kHz
  {  25,  11000, 0.60,      0,    0,   0,    0,   0,   0.06, 0.31, 0,     0,   -200, kNoClock,       0,   0,      0,    0, false, 0.0,  0,    0,   true  },  // DIFFUSE: each pass smears further
};

// ---------------------------------------------------------------------------------------------------- one pass through a machine
struct Segment
{
    double sr = 48000; int style = kClean; StyleDef d = kStyleDefs[0];
    Line line; Biquad fbHP, fbLP, aa1, aa2, aa3, rc1, rc2, rc3, hp, bump, top; OnePole soft, nzLP; Biquad ap[4]; Rng rng;
    double cur = 4800, target = 4800;             // delay in samples: where the read head is, where it is going
    double xfFrom = 4800, xf = 1.0;               // crossfade styles: the old distance and the progress 0..1
    double phase = 0, held = 0, prevIn = 0;       // clock
    double blepNow = 0, blepNext = 0, heldOut = 0; // band-limited steps of the held value (one sample late)
    double envC = 0, envE = 0;                    // compander detectors
    double wowPh = 0, flutPh = 0, chorPh = 0, flutDrift = 0;
    double clockHz = 0, noiseAmp = 0, glideCoef = 0;
    double loopGain = 0.4, bumpNow = -1.0, bumpHzNow = 0;
    static constexpr double kCompFloor = 0.0173;          // under -35 dBFS (compressed) the pair stops moving: 15 dB up going in, 15 dB down coming out
    int quietFor = 0; bool asleep = false;        // nothing has come in for longer than the whole line holds: nothing can come out
    double lastOut = 0, ramp = 0, age = 1.0, prog = 0, revPh = 0, userMod = 0, charSec = 0, modNow = 0, modStep = 0; int modCount = 0; bool reverse = false, over = false; Over2 os;
    uint64_t seed = 1;

    void prepare (double sampleRate, double maxSeconds, uint64_t sd)
    {
        sr = sampleRate; seed = sd; chorPh = 0.25 * (double) (sd % 4); rng.s = sd * 0x9E3779B97F4A7C15ULL; line.prepare ((int) (maxSeconds * sr) + 64); reset();
    }
    void reset()
    {
        line.clear(); for (auto* b : { &fbHP, &fbLP, &aa1, &aa2, &aa3, &rc1, &rc2, &rc3, &hp, &bump, &top }) b->reset(); blepNow = blepNext = 0; heldOut = 0; for (auto& a : ap) a.reset();
        soft.reset(); nzLP.reset(); os.reset(); prog = 0; revPh = 0; modNow = modStep = 0; modCount = 0; quietFor = 0; asleep = true; phase = held = prevIn = envC = envE = 0; xf = 1.0; cur = target; xfFrom = target; lastOut = 0;
    }
    void sleep() { asleep = true; for (auto* b : { &fbHP, &fbLP, &aa1, &aa2, &aa3, &rc1, &rc2, &rc3, &hp, &bump, &top }) b->reset(); for (auto& a : ap) a.reset(); soft.reset(); nzLP.reset(); os.reset(); prog = 0; envC = envE = 0; held = prevIn = heldOut = blepNow = blepNext = 0; }
    void setStyle (int s) { style = s; update(); }
    void setMod (double m) { m = clampd (m, 0.0, 1.0); if (std::abs (m - userMod) > 1.0e-4) { userMod = m; update(); } }
    void setAge (double a) { a = clampd (a, 0.0, 2.0); if (std::abs (a - age) > 1.0e-4) { age = a; update(); } }
    double fbLo = -1, fbHi = -1;
    void setFeedbackFilters (double lowHz, double highHz)
    { if (lowHz == fbLo && highHz == fbHi) return; fbLo = lowHz; fbHi = highHz; if (lowHz <= 20.5) fbHP.flat(); else fbHP.highpass (lowHz, 0.707, sr); if (highHz >= 19900.0) fbLP.flat(); else fbLP.lowpass (highHz, 0.707, sr); }
    void snap() { cur = target; xfFrom = target; xf = 1.0; ramp = 0; }
    // The head bump lifts every pass a little around its frequency. In a loop that lift comes on top of the feedback: at 86 %
    // a 3.5 dB bump made the loop louder than what went in, and it rang at the bump for ever. So the bump is held to what the
    // feedback leaves room for (all of it up to about 64 % on LOOP, none from 96 % up).
    void setLoopGain (double fb) { fb = clampd (fb, 0.0, 1.05); if (std::abs (fb - loopGain) < 0.002) return; loopGain = fb; setBump(); }
    void setBump()
    {
        if (d.bumpDb == 0) { bump.flat(); bumpNow = -1.0; return; }
        const double room = -20.0 * std::log10 (std::max (loopGain, 0.05)) - 0.4, db = clampd (room, 0.0, d.bumpDb);
        if (std::abs (db - bumpNow) < 0.02 && bumpHzNow == d.bumpHz) return;
        bumpNow = db; bumpHzNow = d.bumpHz; if (db < 0.02) bump.flat(); else bump.peak (d.bumpHz, 0.9, db, sr);
    }
    void setTarget (double samples)
    {
        if (d.diffuse) samples -= 0.0021 * sr;                                        // the smear of one pass arrives about 2 ms late: start that much sooner
        if (clockHz > 0) samples -= 1.0;                                             // the band-limited sampler is one sample late
        if (kStyleDefs[style].drive > 0) samples -= (double) Over2::kLate;            // and so is the oversampled saturation, by 15
        samples = clampd (samples, 8.0, (double) line.mask - 16.0);
        if (std::abs (samples - target) < 0.01) return;
        if (d.glide <= 0) { xfFrom = xfFrom * (1 - xf) + target * xf; if (xf >= 1.0) xfFrom = target; xf = 0.0; }
        target = samples; update();
        if (d.clock != kNoClock) ramp = (target - cur) / std::max (target, 16.0);    // a clocked machine plays what it holds at the new clock: old time / new time, for one new time
    }
    void update()                                    // everything that depends on the delay time, the style and AGE
    {
        d = kStyleDefs[style];                           // AGE: 1 = the machine as it was, 0 = nearly new, 2 = worn out
        d.wowPct *= age; d.flutPct *= age; if (d.drive > 0) d.drive *= 0.12 + 0.88 * age;   // nearly new is nearly clean (it kept 40 % of the saturation at AGE 0)
        d.noiseDb = age > 0.02 && d.noiseDb > -150 ? d.noiseDb + 20.0 * std::log10 (age) : -200.0;
        d.highCut = std::min (20000.0, d.highCut * std::pow (2.0, (1.0 - age) * 0.7));
        if (d.bits > 0) d.bits = (int) std::lround (clampd (d.bits + (1.0 - age) * 4.0, 6.0, 16.0));
        if (d.clock == kFixedClock) d.fixedRate *= std::pow (2.0, 1.0 - age);
        if (userMod > 0) { d.chorusPct += 0.5 * userMod; if (d.chorusHz <= 0) d.chorusHz = 0.7; }      // MOD: a slow chorus on every pass, in any style
        over = d.drive > 0;                                                                  // the curved styles run their saturation at twice the rate
        noiseAmp = d.noiseDb > -150 ? db2lin (d.noiseDb) : 0.0; glideCoef = d.glide > 0 ? coef (d.glide, sr) : 0.0;
        const double sec = charSec > 0 ? charSec : target / sr; double top1 = d.highCut;
        if (d.clock == kChipClock)
        {
            const double chips = std::ceil (std::max (sec, 1.0e-3) / d.chipSpan); clockHz = d.stages * chips / (2.0 * std::max (sec, 1.0e-3));
            if (noiseAmp > 0) noiseAmp = db2lin (d.noiseDb + 2.0 * std::log2 (chips)); // every chained chip adds its own hiss
            top1 = d.highCut * std::pow (chips, -0.12);                              // and takes a little off the top
        }
        else if (d.clock == kRackClock) { clockHz = sec <= 0.4 ? 40000.0 : (sec <= 0.8 ? 20000.0 : 10000.0); top1 = std::min (d.highCut, clockHz * 0.42); }
        else if (d.clock == kFixedClock) clockHz = d.fixedRate;
        else clockHz = 0;
        clockHz = std::min (clockHz, sr);
        aa3.flat(); rc3.flat();
        if (d.clock == kChipClock)                                                   // 6th-order Butterworth each side of the chips
        { aa1.lowpass (top1, 0.5176, sr); aa2.lowpass (top1, 0.7071, sr); aa3.lowpass (top1, 1.9319, sr); rc1.lowpass (top1, 0.5176, sr); rc2.lowpass (top1, 0.7071, sr); rc3.lowpass (top1, 1.9319, sr); }
        else { aa1.lowpass (top1, 0.54, sr); aa2.lowpass (top1, 1.31, sr); rc1.lowpass (top1, 0.54, sr); rc2.lowpass (top1, 1.31, sr); }   // 4th-order
        if (d.clock == kFixedClock) { aa1.flat(); aa2.lowpass (d.highCut * 1.6, 0.6, sr); }   // the toy has almost no filter in front: it aliases
        if (d.clock == kNoClock) { aa1.flat(); aa2.flat(); rc1.flat(); if (top1 >= 20000.0) rc2.flat(); else rc2.lowpass (top1, d.highQ, sr); }
        if (d.clock == kRackClock) top.peak (std::min (13000.0, clockHz * 0.33), 0.8, 4.5, sr); else top.flat();   // makes up for the droop of the sampler
        hp.highpass (d.lowCut, 0.707, sr);
        setBump();
        soft.set (d.softTop > 0 ? d.softTop : sr * 0.49, sr); nzLP.set (d.clock == kNoClock ? 6000.0 : top1, sr);
        if (d.diffuse) { static const double f[4] = { 310, 870, 1900, 4300 }; for (int i = 0; i < 4; ++i) ap[i].allpass (f[i] * (1.0 + 0.07 * (double) ((seed + (uint64_t) i) % 5)), 0.55, sr); }
    }
    inline double saturate (double x) const
    {
        if (d.drive <= -1.5) { const double a = std::abs (x), a2 = a * a, a6 = a2 * a2 * a2; return x / std::pow (1.0 + a6, 1.0 / 6.0); }
        if (d.drive < 0) { const double a = std::abs (x); return a <= 0.75 ? x : std::copysign (0.75 + 0.25 * std::tanh ((a - 0.75) / 0.25), x); }
        if (d.drive == 0) return x;
        const double y = std::tanh (d.drive * x) / d.drive;
        return d.asym > 0 ? y + d.asym * d.drive * y * y : y;                            // a little even-harmonic bend (its dc goes in the playback high-pass)
    }
    inline double tick (double x)
    {
        if (x > -1.0e-9 && x < 1.0e-9)
        {
            // A pass that holds nothing takes a new delay time at once. (It used to keep the old one while it slept and glide
            // to the new one under the next sound that came in: the first throw after a change came out bent.)
            if (asleep) { if (cur != target) snap(); return 0.0; }
            if (++quietFor > line.mask + (int) sr) { sleep(); if (cur != target) snap(); return 0.0; }
            if (cur != target && quietFor > (int) std::max (cur, target) + (int) (0.1 * sr)) snap();
        }
        else
        {
            // Waking up: the pass holds nothing yet, so it takes the delay time it should have at once, before the sound
            // goes in. (Just after prepare the time was set from the default tempo; the host's tempo arrives with the first
            // block, and gliding there under the first notes bent the first echoes.)
            if (asleep && cur != target) snap();
            quietFor = 0; asleep = false;
        }
        // into the machine
        x = fbLP.tick (fbHP.tick (x));
        { const double a = std::abs (x); if (a > 0.9) x = std::copysign (0.9 + 0.5 * std::tanh ((a - 0.9) / 0.5), x); }   // nothing in the loop can pass 1.4: feedback above 1 sings, it does not explode
        // 2:1 in. The detector listens to the compressed signal, as the expander on the way out does: the two gains then mirror
        // each other also on the front of a sound. (With the detector on the input the front went through at full gain and the
        // expander took it for a loud sound and raised it again; every repeat came back with a bigger front, and the loop grew.)
        if (d.compander) { x *= 0.1 / std::max (envC, kCompFloor); const double a = std::abs (x); envC += (a - envC) * (a > envC ? 0.04 : 0.0007) * (48000.0 / sr); }
        x = over ? os.run (x, [this] (double v) { return saturate (v); }) : saturate (x);
        x = aa3.tick (aa2.tick (aa1.tick (x)));
        if (clockHz > 0)
        {
            const double inc = clockHz / sr; phase += inc;
            if (phase >= 1.0)
            {
                phase -= 1.0; const double frac = phase / inc; double v = x - (x - prevIn) * frac;      // the value at the clock instant
                if (d.bits > 0) { const double q = (double) (1 << (d.bits - 1)); v = clampd (v, -1.0, 1.0); v = std::trunc (v * q) / q; }   // towards zero: a dying tail reaches nothing (rounding to the nearest step let it sit on the last one for ever)
                const double h = v - held, dd = frac;                                  // dd: how long ago (in samples) the step happened
                blepNow += h * (dd * dd * 0.5); blepNext = -h * ((1.0 - dd) * (1.0 - dd) * 0.5); held = v;   // two-point band-limited step
            }
            prevIn = x; const double out = heldOut + blepNow; heldOut = held; blepNow = blepNext; blepNext = 0; x = out;
        }
        line.write (x);

        // the read head
        double dist;
        if (d.clock != kNoClock) { if (ramp != 0) { cur += ramp; if ((ramp < 0 && cur <= target) || (ramp > 0 && cur >= target)) { cur = target; ramp = 0; } } dist = cur; }
        else if (d.glide > 0) { cur = target + glideCoef * (cur - target); dist = cur; }
        else             { cur = target; dist = target; }
        // the speed errors move slowly: work them out every 16 samples and glide in between
        if (--modCount <= 0)
        {
            modCount = 16; double t = 0.0; const double step = 16.0 / sr;
            if (d.wowPct > 0)  { wowPh += d.wowHz * step; if (wowPh >= 1) wowPh -= 1; t += (d.wowPct * 0.01 / (2 * kPi * d.wowHz)) * sr * std::sin (2 * kPi * wowPh); }
            if (d.flutPct > 0) { flutDrift += (rng.next() - flutDrift) * (12.0 * step); flutPh += d.flutHz * (1.0 + 0.25 * flutDrift) * step; if (flutPh >= 1) flutPh -= 1;
                                 t += (d.flutPct * 0.01 / (2 * kPi * d.flutHz)) * sr * std::sin (2 * kPi * flutPh); }
            if (d.chorusPct > 0) { chorPh += d.chorusHz * step; if (chorPh >= 1) chorPh -= 1; t += (d.chorusPct * 0.01 / (2 * kPi * d.chorusHz)) * sr * std::sin (2 * kPi * chorPh); }
            modStep = (t - modNow) / 16.0;
        }
        modNow += modStep; const double m = modNow;
        double y;
        if (reverse)
        {   // two heads run backwards through the last two repeat times, half a pass apart, each fading in and out: what went in comes out backwards, one repeat time late on average
            revPh += 1.0 / std::max (dist, 64.0); if (revPh >= 1.0) revPh -= 1.0;
            const double p2 = revPh + 0.5 - (revPh >= 0.5 ? 1.0 : 0.0), w1 = std::sin (kPi * revPh), w2 = std::sin (kPi * p2);
            y = line.read (4.0 + 2.0 * dist * revPh) * w1 * w1 + line.read (4.0 + 2.0 * dist * p2) * w2 * w2;
        }
        else if (d.glide <= 0 && xf < 1.0) { xf = std::min (1.0, xf + 1.0 / (0.03 * sr)); const double g = 0.5 - 0.5 * std::cos (kPi * xf); y = line.read (xfFrom + m) * (1 - g) + line.read (dist + m) * g; }
        else y = line.read (dist + m);

        // out of the machine
        y = top.tick (rc3.tick (rc2.tick (rc1.tick (y))));
        if (d.compander) { const double a = std::abs (y); envE += (a - envE) * (a > envE ? 0.04 : 0.0007) * (48000.0 / sr); y *= std::max (envE, kCompFloor) / 0.1; }   // 1:2 out
        y = bump.tick (hp.tick (y)); if (d.softTop > 0) y = soft.lp (y);
        // the hiss belongs to the echoes: it is there while they are, and goes when they have died away (under -54 dBFS)
        { const double a = std::abs (y); prog += (a - prog) * (a > prog ? 0.01 : 1.0 / (0.6 * sr)); }
        // never more than a fifth of the sound it rides on: its own hiss, coming round again, cannot hold it open
        if (noiseAmp > 0 && prog > 1.0e-5) y += nzLP.lp (rng.next()) * std::min (noiseAmp * 2.0 * clampd (prog / 0.002, 0.0, 1.0), 0.2 * prog);
        if (d.diffuse) for (auto& a : ap) y = a.tick (y);
        lastOut = y; return y;
    }
};

// ---------------------------------------------------------------------------------------------------- THROW: catch the ends of phrases
struct Throw
{
    double sr = 48000; Line look; double env = 0, peak = 0, gate = 0, gateTarget = 0; int quiet = 0, openLeft = 0; bool inPhrase = false, ringing = false; double phraseLen = 0;
    void prepare (double s) { sr = s; look.prepare ((int) (1.2 * sr)); reset(); }
    void reset() { look.clear(); env = peak = gate = gateTarget = 0; quiet = openLeft = 0; inPhrase = ringing = false; phraseLen = 0; }
    // lookSamples: how far back the send reads. gapSamples: silence that counts as the end of a phrase. under: how much is sent while the phrase runs.
    // Returns the delayed send. 'ringing' is true from a throw until the next phrase begins.
    // level: how much of the thrown ending is sent (1 = all of it); under and level are both shares of the input
    inline double tick (double x, double key, int lookSamples, int gapSamples, double under, double level = 1.0)
    {
        look.write (x);
        const double a = std::abs (key); env += (a - env) * (a > env ? 1.0 / (0.004 * sr) : 1.0 / (0.03 * sr));
        peak = std::max (env, peak * (1.0 - 1.0 / (4.0 * sr)));
        const bool active = env > peak * 0.063 && env > 0.0006;                         // within 24 dB of the recent level and above -64 dBFS
        if (active) { quiet = 0; if (! inPhrase) { inPhrase = true; phraseLen = 0; ringing = false; } phraseLen += 1; }
        else if (inPhrase && ++quiet >= gapSamples)
        {
            inPhrase = false;
            if (phraseLen > 0.06 * sr) { openLeft = std::max (1, lookSamples - gapSamples); ringing = true; }   // the tail that is still inside the look-back window
        }
        gateTarget = openLeft > 0 ? 1.0 : 0.0; if (openLeft > 0) --openLeft;
        gate += (gateTarget - gate) * (1.0 / (0.006 * sr));
        return look.read ((double) lookSamples + 1.0) * (under + (level - under) * gate);
    }
    // The learned map knows where each phrase ends before it gets there. The send still goes through the look-back (so the
    // delay is laid out the same as when listening live); 'open' is the map's gate for the sound that is leaving it now.
    inline double mapped (double x, bool open, double under, double level, int lookSamples)
    {
        look.write (x); gateTarget = open ? 1.0 : 0.0; gate += (gateTarget - gate) * (1.0 / (0.006 * sr));
        return look.read ((double) lookSamples + 1.0) * (under + (level - under) * gate);
    }
};

// ---------------------------------------------------------------------------------------------------- CLEAR: the echoes step aside, band by band
struct Clear
{
    static constexpr int kBands = 6;
    double sr = 48000; Biquad det[kBands], det2[kBands], eq[2][kBands]; double env[kBands] = {}, peak = 0, cutDb[kBands] = {}; int count = 0;
    const double fc[kBands] = { 150, 400, 1000, 2500, 5000, 10000 };
    void prepare (double s) { sr = s; for (int b = 0; b < kBands; ++b) { det[b].bandpass (fc[b], 1.4, sr); det2[b].bandpass (fc[b], 1.4, sr); for (int c = 0; c < 2; ++c) eq[c][b].flat(); } reset(); }
    void reset() { for (int b = 0; b < kBands; ++b) { det[b].reset(); det2[b].reset(); env[b] = 0; cutDb[b] = 0; for (int c = 0; c < 2; ++c) eq[c][b].reset(); } peak = 0; count = 0; }
    inline void feed (double key, double depth)                                          // key: the dry signal (plus any linked tracks)
    {
        double total = 0;
        for (int b = 0; b < kBands; ++b) { const double v = std::abs (det2[b].tick (det[b].tick (key))); env[b] += (v - env[b]) * (v > env[b] ? 1.0 / (0.005 * sr) : 1.0 / (0.14 * sr)); total = std::max (total, env[b]); }
        peak = std::max (total, peak * (1.0 - 1.0 / (3.0 * sr)));
        if (++count >= 32)
        {
            count = 0;
            for (int b = 0; b < kBands; ++b)
            {
                const double rel = lin2db (env[b]) - lin2db (std::max (peak, 1.0e-5));           // against the loudest band lately
                const double presence = env[b] > 0.0005 ? clampd ((rel + 20.0) / 12.0, 0.0, 1.0) : 0.0;   // within 8 dB of it: full; 20 dB under: none
                cutDb[b] = -14.0 * depth * presence;
                for (int c = 0; c < 2; ++c) { if (cutDb[b] < -0.05) eq[c][b].peak (fc[b], 1.3, cutDb[b], sr); else eq[c][b].flat(); }
            }
        }
    }
    inline double wet (int ch, double x) { for (int b = 0; b < kBands; ++b) x = eq[ch][b].tick (x); return x; }
};

// ---------------------------------------------------------------------------------------------------- the engine
struct Params
{
    int    style = kClean;
    double timeSec = 0.375;        // one repeat
    double feedback = 0.4;         // level of each repeat against the one before (0 .. 1.05)
    double swing = 0.0;            // -0.5 .. 0.5: odd repeats late (+) or early (-), even repeats stay on the grid
    double feel = 0.0;             // -0.1 .. 0.1: all repeats rushed (-) or dragged (+), as a share of the time
    double accent = 0.0;           // -1 .. 1: odd repeats louder (+) or even repeats louder (-)
    bool   pingPong = false;
    double width = 1.0;            // 0 mono .. 1 as is .. 2 wide
    double lowCut = 20, highCut = 20000;   // in the loop, on top of the machine
    double dry = 1.0, wet = 0.6;   // output levels of the input and of the echoes (0 .. 1)
    double rightRatio = 1.0;       // the right side's time against the left's (ignored in ping-pong)
    double age = 1.0;              // 0 nearly new .. 1 the machine as it was .. 2 worn out
    bool   reverse = false;        // each pass plays what it holds backwards
    double beatPhase = -1.0;       // reverse: where we are inside one repeat time on the host's grid (0 .. 1), or -1 to run free
    double mod = 0.0;              // 0 .. 1: a slow chorus on the repeats
    bool   listen = false;         // DELTA: the echoes only (never saved)
    double clear = 0.0;            // 0 .. 1
    int    throwMode = 0;          // 0 off, 1 auto (phrase ends), 2 hold (throwHold)
    bool   throwHold = false;
    double throwGap = 0.30;        // seconds of silence that end a phrase (a breath between words is 0.1 to 0.25)
    double throwLevel = 1.0;       // how much of a thrown ending goes to the delay (UNDER is how much of the rest does)
    bool   throwCut = false;       // the echoes of a throw stop when the next phrase starts
    bool   mapped = false;         // THROW AUTO follows the learned map this block (the gate comes in with process())
    bool   mapRinging = false;     // mapped: a throw has ended and the next phrase has not begun
    double throwTail = 0.6;        // seconds of the phrase end that are sent at most (never more than one repeat time, less the gap)
    double throwUnder = 0.0;       // auto: how much of the sound still goes to the delay while the phrase runs (0 .. 1)
    double throwRing = 0.0;        // auto: how much longer a thrown ending repeats than the rest (0 .. 1), until the next phrase begins
    bool   freeze = false;
    bool   eco = false;            // the light engine: two passes in a loop. Off: the first six repeats are separate, and each has its own level, pan and mute
    bool   inspect = false;        // INSPECT: the live delay stops; a captured sound is played one repeat at a time
    double repGain[6] = { 1, 1, 1, 1, 1, 1 }, repPan[6] = { 0, 0, 0, 0, 0, 0 }; bool repMute[6] = { false, false, false, false, false, false };
    double drive = 0.0;            // dB into the machine (the output is turned down by the same amount)
};

struct Engine
{
    static constexpr double kMaxSeconds = 2.7;                        // the longest one pass can be: half a megabyte a pass at 48 kHz
    static constexpr int kReps = 6;                                   // the repeats that can be shaped one by one
    double sr = 48000; Params p; Segment seg[2][kReps]; Segment aud[2][kReps]; Throw thr[2]; Clear clear;
    double fbState[2] = { 0, 0 }, sendGate = 1.0, inGain = 1, outGain = 1, fbSmooth = 0.4, drySmooth = 1, wetSmooth = 0.6, widthSmooth = 1, accSmooth = 0;
    double gS[kReps] = { 1, 1, 1, 1, 1, 1 }, pS[kReps] = { 0, 0, 0, 0, 0, 0 };
    int lookSamples = 0; double gapLive = 0.12; int cutPhase = 0, cutIdx = 0, cutAt = -1; double cutGain = 1.0; bool wasRinging = false; bool wasInspect = false, wasEco = false;
    std::atomic<float> meterGate { 0.0f }, meterClear { 0.0f };       // for the display: how open THROW is, how many dB CLEAR is taking off on average

    // INSPECT: the last sound that came in, and the repeat that is being played from it
    std::vector<float> ring[2], snip[2]; int ringPos = 0, ringMask = 0, snipLen = 0;
    int playRep = -1, playPos = 0, playTail = 0, seenToken = 0;
    std::atomic<int> audToken { 0 }, audRep { 0 }, playingNow { -1 }, snipLenNow { 0 };
    std::atomic<bool> audHold { false };
    std::atomic<float> snipPeak { 0.0f };
    float snipShape[64] = {};                                         // the captured sound in 64 points, for the picture
    void audition (int repeat) { audRep.store (repeat); audToken.fetch_add (1); }      // 0 = the captured sound itself, 1 .. 6 = that repeat. Call from any thread.

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            for (int s = 0; s < kReps; ++s) { seg[c][s].prepare (sr, kMaxSeconds, (uint64_t) (1 + c * 2 + s)); aud[c][s].prepare (sr, 0.08, (uint64_t) (1 + c * 2 + s)); }
            thr[c].prepare (sr);
            int n = 1; while (n < (int) (2.2 * sr)) n <<= 1; ring[c].assign ((size_t) n, 0.0f); ringMask = n - 1; snip[c].assign ((size_t) (2.05 * sr), 0.0f);
        }
        ringPos = 0; snipLen = 0; playRep = -1; clear.prepare (sr); setParams (p, true); snap();
    }
    void snap() { for (auto& ch : seg) for (auto& s : ch) s.snap(); for (auto& ch : aud) for (auto& s : ch) s.snap(); }
    void reset() { for (auto& ch : seg) for (auto& s : ch) s.reset(); for (auto& t : thr) t.reset(); clear.reset(); fbState[0] = fbState[1] = 0; cutPhase = 0; cutGain = 1.0; cutAt = -1; wasRinging = false; }

    void setParams (const Params& np, bool force = false)
    {
        const bool styleChanged = force || np.style != p.style; p = np;
        const double t = clampd (p.timeSec * (1.0 + p.feel), 0.002, 2.0);
        const double tA = t * (1.0 + p.swing), tB = t * (1.0 - p.swing);
        // the most the loop can be asked for with these settings (RING raises it after a throw, FREEZE holds it at 1)
        const double fbSet = clampd (p.feedback, 0.0, 1.05), fbMax = p.freeze ? 1.0 : (p.throwMode == 1 ? std::max (fbSet, fbSet + p.throwRing * std::max (0.0, 0.92 - fbSet)) : fbSet);
        // THROW in auto reads the input a little late (to know that a phrase has ended) and the first pass is shortened by as much
        lookSamples = 0;
        // Live, the wait cannot be longer than the repeat lets it: at least 0.15 s of the word must be left to send. (LEARN has no such limit.)
        gapLive = std::min (p.throwGap, std::max (0.06, tA - 0.004 - 0.15));
        // (The learned map sends through the same look-back, with its gate as much later: the first pass is the same length with
        // the song running or stopped, and nothing has to glide when the song starts.)
        if (p.throwMode == 1) { const double look = std::min (p.throwTail + gapLive, tA - 0.004); lookSamples = (int) std::max (0.0, look * sr); }
        for (int c = 0; c < 2; ++c)
        {
            const double k = (c == 1 && ! p.pingPong) ? clampd (p.rightRatio, 0.25, 4.0) : 1.0;
            for (int s = 0; s < kReps; ++s)
            {
                const bool used = ! p.eco || s < 2;                         // ECO runs only the first two passes
                if (styleChanged) { seg[c][s].setStyle (p.style); aud[c][s].setStyle (p.style); }
                if (used) { seg[c][s].setAge (p.age); seg[c][s].setMod (p.mod); seg[c][s].setFeedbackFilters (p.lowCut, p.highCut); seg[c][s].setLoopGain (fbMax); }
                if (p.inspect) { aud[c][s].setAge (p.age); aud[c][s].setMod (p.mod); aud[c][s].setFeedbackFilters (p.lowCut, p.highCut); }
                auto& g = seg[c][s]; g.reverse = p.reverse;
                if (p.reverse && p.beatPhase >= 0) { double dph = p.beatPhase - g.revPh; dph -= std::round (dph); if (std::abs (dph) > 0.02) g.revPh = p.beatPhase; }   // turn round on the beat
                const double own = (s & 1) ? tB : tA;                       // odd repeats (1st, 3rd, 5th pass) take the swung time
                g.setTarget (s == 0 ? std::max (own * k * sr - (double) lookSamples, 0.004 * sr) : own * k * sr);
                // the audition copies answer at once (8 ms a pass) but sound like the real time
                if (! p.inspect) continue;
                if (std::abs (aud[c][s].charSec - own * k) > 1.0e-6) { aud[c][s].charSec = own * k; aud[c][s].update(); }
                aud[c][s].setTarget (0.008 * sr + (kStyleDefs[p.style].drive > 0 ? (double) Over2::kLate : 0.0) + (kStyleDefs[p.style].clock != kNoClock ? 1.0 : 0.0));
            }
        }
        inGain = db2lin (p.drive); outGain = 1.0 / inGain;
    }

    static inline double ceiling (double v) { const double a = std::abs (v); return a > 0.9 ? std::copysign (0.9 + 0.5 * std::tanh ((a - 0.9) / 0.5), v) : v; }   // the echoes can never pass 1.4

    void capture()                                                     // INSPECT begins: keep the last repeat time of sound
    {
        const int len = (int) clampd (clampd (p.timeSec, 0.2, 2.0) * sr, 64.0, (double) snip[0].size()); const int fade = std::min (len / 4, (int) (0.004 * sr)); float pk = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i)
        {
            float v = ring[c][(size_t) ((ringPos - len + i) & ringMask)]; if (i < fade) v *= (float) i / (float) fade; if (i >= len - fade) v *= (float) (len - 1 - i) / (float) fade;
            snip[c][(size_t) i] = v; pk = std::max (pk, std::abs (v));
        }
        { const int step = std::max (1, len / 64); for (int i = 0; i < 64; ++i) { float best = 0; for (int k = 0; k < step && i * step + k < len; ++k) { const float x = snip[0][(size_t) (i * step + k)]; if (std::abs (x) > std::abs (best)) best = x; } snipShape[i] = pk > 1.0e-6f ? best / pk : 0.0f; } }
        snipLen = len; snipLenNow.store (len); snipPeak.store (pk); playRep = -1; playingNow.store (-1);
    }

    // key: what CLEAR listens to (the dry signal when null). All buffers hold n samples.
    // CUT: the echoes of a throw stop when the next phrase starts. The wet fades out (20 ms), the passes are emptied, it fades back in.
    void flush() { if (cutPhase != 1 && cutPhase != 2) cutPhase = 1; }       // empties the delay whatever CUT says (the song stopped while it could never end)
    void startCut() { if (p.throwCut && p.throwMode == 1 && ! p.freeze && cutPhase != 1 && cutPhase != 2) cutPhase = 1; }

    // mapGate: with p.mapped, one value a sample, above 0.5 over the words that the learned map throws, lookSamples late
    void process (float* L, float* R, int n, const float* keyL = nullptr, const float* keyR = nullptr, const float* mapGate = nullptr)
    {
        const bool inspect = p.inspect && ! p.eco;
        if (inspect && ! wasInspect) capture();
        if ((! inspect && wasInspect) || p.eco != wasEco) { reset(); }           // back to the live delay, or another engine: start clean
        wasInspect = inspect; wasEco = p.eco;
        if (inspect) { runInspect (L, R, n); return; }

        const double fbBase = clampd (p.feedback, 0.0, 1.05);
        const int gapS = (int) (gapLive * sr);
        const bool mapped = p.mapped && mapGate != nullptr && p.throwMode == 1;
        if (mapped) thr[0].ringing = thr[1].ringing = p.mapRinging;
        if (cutPhase == 2)
        {   // empty the passes, a few a block so that a small block is never held up
            for (int budget = std::max (1, n / 128); budget > 0 && cutIdx < 2 * kReps; --budget, ++cutIdx) seg[cutIdx / kReps][cutIdx % kReps].reset();
            if (cutIdx >= 2 * kReps) { cutPhase = 3; fbState[0] = fbState[1] = 0; }
        }
        for (int i = 0; i < n; ++i)
        {
            if (i == cutAt) startCut();
            if (! mapped) { const bool r = p.throwMode == 1 && thr[0].ringing; if (wasRinging && ! r) startCut(); wasRinging = r; }   // live: the next phrase has begun
            if (cutPhase == 1) { cutGain -= 1.0 / (0.02 * sr); if (cutGain <= 0) { cutGain = 0; cutPhase = 2; cutIdx = 0; } }
            else if (cutPhase == 3) { cutGain += 1.0 / (0.015 * sr); if (cutGain >= 1) { cutGain = 1; cutPhase = 0; } }
            const bool ring2 = p.throwMode == 1 && thr[0].ringing;
            // HOLD with the repeats over 100 %: it runs away while THROW is held and dies away (at 90 %) once it is let go
            const double fbHeld = (p.throwMode == 2 && ! p.throwHold && fbBase > 1.0) ? 0.9 : fbBase;
            const double fbT = p.freeze ? 1.0 : (ring2 ? fbBase + p.throwRing * std::max (0.0, 0.92 - fbBase) : fbHeld);
            fbSmooth += (fbT - fbSmooth) * (fbT < fbSmooth && ! ring2 && p.throwMode == 1 ? 0.0002 : 0.002);   // a ringing throw lets go over about a tenth of a second
            drySmooth += ((p.listen ? 0.0 : p.dry) - drySmooth) * 0.002; wetSmooth += (p.wet - wetSmooth) * 0.002; widthSmooth += (p.width - widthSmooth) * 0.002; accSmooth += (p.accent - accSmooth) * 0.002;
            const double dry[2] = { L[i], R[i] };
            ring[0][(size_t) ringPos] = L[i]; ring[1][(size_t) ringPos] = R[i]; ringPos = (ringPos + 1) & ringMask;
            const double key[2] = { keyL ? keyL[i] : dry[0], keyR ? keyR[i] : dry[1] };
            if (p.clear > 0.001) clear.feed (0.5 * (key[0] + key[1]), p.clear);

            double in[2] = { dry[0] * inGain, dry[1] * inGain };
            if (p.pingPong) in[0] = in[1] = 0.5 * (in[0] + in[1]);
            const double gT = p.freeze ? 0.0 : (p.throwMode == 2 ? (p.throwHold ? 1.0 : 0.0) : 1.0); sendGate += (gT - sendGate) * (1.0 / (0.006 * sr));
            const double gO = 1.0 + std::max (-1.0, std::min (0.0, accSmooth)) * 0.75, gE = 1.0 - std::max (0.0, std::min (1.0, accSmooth)) * 0.75;
            double wl = 0, wr = 0;
            if (p.eco)
            {   // two passes in a loop: the 1st, 3rd, 5th ... repeat leaves the first, the 2nd, 4th ... the second
                double odd[2] = { 0, 0 }, even[2] = { 0, 0 };
                for (int c = 0; c < (p.pingPong ? 1 : 2); ++c)
                {
                    double send = in[c] * sendGate;
                    if (p.throwMode == 1 && ! p.freeze) send = mapped ? thr[c].mapped (in[c], mapGate[i] > 0.5f, clampd (p.throwUnder, 0.0, 1.0), clampd (p.throwLevel, 0.0, 1.0), lookSamples)
                                                                     : thr[c].tick (in[c], 0.5 * (dry[0] + dry[1]), lookSamples, gapS, clampd (p.throwUnder, 0.0, 1.0), clampd (p.throwLevel, 0.0, 1.0));
                    if (cutPhase == 2) { fbState[c] = 0; continue; }
                    const double a = seg[c][0].tick (send + fbState[c] * fbSmooth);
                    const double b = seg[c][1].tick (a * fbSmooth);
                    fbState[c] = b; odd[c] = a; even[c] = b;
                }
                if (p.pingPong) { wl = odd[0] * gO; wr = even[0] * gE; }
                else            { wl = odd[0] * gO + even[0] * gE; wr = odd[1] * gO + even[1] * gE; }
            }
            else
            {   // six passes in a row, each one a repeat with its own output; the 5th and 6th also close the loop for everything after
                for (int k = 0; k < kReps; ++k) { gS[k] += ((p.repMute[k] ? 0.0 : p.repGain[k]) - gS[k]) * 0.002; pS[k] += (p.repPan[k] - pS[k]) * 0.002; }
                for (int c = 0; c < (p.pingPong ? 1 : 2); ++c)
                {
                    double send = in[c] * sendGate;
                    if (p.throwMode == 1 && ! p.freeze) send = mapped ? thr[c].mapped (in[c], mapGate[i] > 0.5f, clampd (p.throwUnder, 0.0, 1.0), clampd (p.throwLevel, 0.0, 1.0), lookSamples)
                                                                     : thr[c].tick (in[c], 0.5 * (dry[0] + dry[1]), lookSamples, gapS, clampd (p.throwUnder, 0.0, 1.0), clampd (p.throwLevel, 0.0, 1.0));
                    if (cutPhase == 2) { fbState[c] = 0; continue; }
                    double r[kReps];
                    r[0] = seg[c][0].tick (send);
                    r[1] = seg[c][1].tick (r[0] * fbSmooth); r[2] = seg[c][2].tick (r[1] * fbSmooth); r[3] = seg[c][3].tick (r[2] * fbSmooth);
                    r[4] = seg[c][4].tick ((r[3] + fbState[c]) * fbSmooth); r[5] = seg[c][5].tick (r[4] * fbSmooth); fbState[c] = r[5];
                    for (int k = 0; k < kReps; ++k)
                    {
                        const double v = r[k] * gS[k] * ((k & 1) ? gE : gO);
                        if (p.pingPong) { const double pos = clampd (((k & 1) ? 1.0 : -1.0) + pS[k], -1.0, 1.0); wl += v * std::min (1.0, 1.0 - pos); wr += v * std::min (1.0, 1.0 + pos); }
                        else if (c == 0) wl += v * std::min (1.0, 1.0 - pS[k]); else wr += v * std::min (1.0, 1.0 + pS[k]);
                    }
                }
            }
            wl *= outGain * cutGain; wr *= outGain * cutGain;
            if (p.clear > 0.001) { wl = clear.wet (0, wl); wr = clear.wet (1, wr); }
            const double mid = 0.5 * (wl + wr), side = 0.5 * (wl - wr) * widthSmooth; wl = mid + side; wr = mid - side;
            wl = ceiling (wl * wetSmooth); wr = ceiling (wr * wetSmooth);
            L[i] = (float) (dry[0] * drySmooth + wl); R[i] = (float) (dry[1] * drySmooth + wr);
        }
        cutAt = -1;
        double cut = 0; for (int b = 0; b < Clear::kBands; ++b) cut += clear.cutDb[b];
        meterClear.store ((float) (p.clear > 0.001 ? cut / Clear::kBands : 0.0));
        meterGate.store ((float) (p.throwMode == 1 ? thr[0].gate : sendGate));
    }

    // INSPECT: nothing live. A click plays the captured sound after so many passes through the machine, once; while the button is held it starts again.
    // It is played at the level of the first repeat (not quieter for being later), with that repeat's own level, pan and mute.
    void runInspect (float* L, float* R, int n)
    {
        const int token = audToken.load();
        if (token != seenToken)
        {
            seenToken = token; playRep = (int) clampd ((double) audRep.load(), 0.0, (double) kReps); playPos = 0; playTail = (int) (0.35 * sr);
            for (auto& ch : aud) for (auto& s : ch) { s.reset(); s.snap(); }
        }
        const double gO = 1.0 + std::max (-1.0, std::min (0.0, p.accent)) * 0.75, gE = 1.0 - std::max (0.0, std::min (1.0, p.accent)) * 0.75;
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < kReps; ++k) { gS[k] += ((p.repMute[k] ? 0.0 : p.repGain[k]) - gS[k]) * 0.002; pS[k] += (p.repPan[k] - pS[k]) * 0.002; }
            wetSmooth += (p.wet - wetSmooth) * 0.002;
            double out[2] = { 0, 0 };
            if (playRep >= 0 && snipLen > 0)
            {
                double x[2] = { 0, 0 };
                if (playPos < snipLen) { x[0] = snip[0][(size_t) playPos]; x[1] = snip[1][(size_t) playPos]; ++playPos; }
                else if (audHold.load()) { playPos = 0; }                                             // held: again from the top
                else if (--playTail <= 0) { playRep = -1; }                                           // let the machine ring out, then stop
                if (playRep == 0) { out[0] = x[0]; out[1] = x[1]; }
                else if (playRep > 0)
                {
                    const int k = playRep - 1;
                    if (p.pingPong) x[0] = x[1] = 0.5 * (x[0] + x[1]);
                    for (int c = 0; c < 2; ++c) { double v = x[c] * inGain; for (int s = 0; s <= k; ++s) v = aud[c][s].tick (v); x[c] = v * outGain * gS[k] * ((k & 1) ? gE : gO) * wetSmooth; }
                    if (p.pingPong) { const double pos = clampd (((k & 1) ? 1.0 : -1.0) + pS[k], -1.0, 1.0); out[0] = x[0] * std::min (1.0, 1.0 - pos); out[1] = x[0] * std::min (1.0, 1.0 + pos); }
                    else { out[0] = x[0] * std::min (1.0, 1.0 - pS[k]); out[1] = x[1] * std::min (1.0, 1.0 + pS[k]); }
                    const double mid = 0.5 * (out[0] + out[1]), side = 0.5 * (out[0] - out[1]) * p.width; out[0] = ceiling (mid + side); out[1] = ceiling (mid - side);
                }
            }
            L[i] = (float) out[0]; R[i] = (float) out[1];
        }
        playingNow.store (playRep); meterClear.store (0.0f); meterGate.store (0.0f);
    }
};
} // namespace recall
