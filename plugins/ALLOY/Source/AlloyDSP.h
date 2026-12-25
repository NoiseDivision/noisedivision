#pragma once
// ALLOY: an analog-style equalizer with digital powers.
//
//   in -> [M/S] -> (CIRCUIT if PRE) -> LOW · LOW MID · HIGH MID · AIR -> NOTCHES -> (CIRCUIT if POST)
//      -> linear-phase part (the LIN bands, one FIR per lane) -> AUTO GAIN -> OUTPUT -> [L/R]
//
// The four musical bands:
//   LOW      a program-EQ low end: BOOST (a resonant shelf) and ATTEN (a wider shelf just above it) at
//            20 / 30 / 60 / 100 Hz. Both at once: the classic bump with a dip above it.
//   LOW MID  a bell, 100 Hz - 1.5 kHz. Proportional Q: small moves are wide, big ones get narrower.
//   HIGH MID a bell, 800 Hz - 8 kHz, proportional Q.
//   AIR      a resonant high shelf (BOOST) and a wider cut (ATTEN) at 5 / 8 / 10 / 12 / 16 / 20 kHz.
// Each band can be: DYN (it acts only when that band rises above its own average), on the MID or
// the SIDE only, or LIN (linear phase: it moves no phase at all; its band goes into one FIR).
// Up to four NOTCHES (narrow bells) are set on the screen. The CIRCUIT (IRON, VALVE or CLEAN) is
// oversampled 2x and can sit before or after the EQ.
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>
#include "VerdictDSP.h"
#include "PeakChange.h"

namespace al
{
enum Band { Low, LowMid, HighMid, Air, kBands };
enum Target { Both, MidOnly, SideOnly };
enum Circuit { Iron, Valve, Clean };
constexpr int kNotches = 4;
inline const float* lowFreqs()  { static const float f[] = { 20.0f, 30.0f, 60.0f, 100.0f }; return f; }
inline const float* airFreqs()  { static const float f[] = { 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f, 20000.0f }; return f; }
constexpr int kLowSteps = 4, kAirSteps = 6;

struct BandSet { bool dyn = false; int target = Both; bool lin = false; };
struct Notch
{
    bool on = false; float freq = 1000.0f, gain = -6.0f, q = 8.0f;
    bool ring = false;      // only when it rings: the cut comes and goes with the resonance (VERDICT's cutter); a boost is always static
    bool isRing() const { return on && ring && gain < 0.0f; }
};

struct Settings
{
    int lowFreq = 2; float lowBoost = 0, lowAtten = 0;            // 0..10
    float lmFreq = 400, lmGain = 0, hmFreq = 3000, hmGain = 0;     // gain dB +-15
    int airFreq = 3; float airBoost = 0, airAtten = 0;
    std::array<BandSet, kBands> band {};
    std::array<Notch, kNotches> notch {};
    int circuit = Valve; float drive = 0; bool post = true;          // drive 0..100
    float outDb = 0; bool autoGain = false;
    float inDb = 0;                     // INPUT: gain staging into everything
    bool power = true;                  // the POWER lamp: off passes the sound through untouched (same latency)
    bool peakGuard = false;             // PEAK GUARD: the output's peaks no higher than the input's (one steady trim, never a limiter)
    bool lowGuard = false;              // LOW GUARD: below 150 Hz nothing is delayed, both sides move together, no narrow or deep notches
};

// ---- biquads (RBJ cookbook), with a magnitude function for the display and the linear-phase FIR
struct Coef { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
inline Coef norm (double B0, double B1, double B2, double A0, double A1, double A2) { return { B0 / A0, B1 / A0, B2 / A0, A1 / A0, A2 / A0 }; }
inline Coef peak (double fs, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40), w = juce::MathConstants<double>::twoPi * std::min (f, fs * 0.49) / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
    return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
inline Coef shelf (double fs, double f, double q, double db, bool high)
{
    const double A = std::pow (10.0, db / 40), w = juce::MathConstants<double>::twoPi * std::min (f, fs * 0.49) / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / (2 * q), sq = 2 * std::sqrt (A) * al;
    if (high) return norm (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                           (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    return norm (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}
inline Coef bandPass (double fs, double f, double q)
{
    const double w = juce::MathConstants<double>::twoPi * std::min (f, fs * 0.45) / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
    return norm (al, 0, -al, 1 + al, -2 * c, 1 - al);
}
inline double magnitude (const Coef& k, double fs, double f)
{
    using C = std::complex<double>;
    const C z1 = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / fs), z2 = z1 * z1;
    return std::abs ((C (k.b0) + C (k.b1) * z1 + C (k.b2) * z2) / (C (1.0) + C (k.a1) * z1 + C (k.a2) * z2));
}
struct Biquad
{
    Coef k; double z1 = 0, z2 = 0;
    float process (float xf) { const double x = xf, y = k.b0 * x + z1; z1 = k.b1 * x - k.a1 * y + z2; z2 = k.b2 * x - k.a2 * y; return (float) y; }
    void reset() { z1 = z2 = 0; }
};

// the proportional Q of the mid bands: wide for small moves, narrower for big ones
inline double propQ (double db) { return 0.45 + 0.085 * std::abs (db); }

// each band's filters at a given "amount" (1 = as set; DYN scales it), up to two biquads
inline int bandCoefs (const Settings& s, int b, double fs, float amt, Coef* out)
{
    int n = 0;
    switch (b)
    {
        case Low:
        {
            const double f = lowFreqs()[juce::jlimit (0, kLowSteps - 1, s.lowFreq)];
            // BOOST: a resonant shelf a little above the step; ATTEN: a wide shelf higher up. Together: the bump
            // below with a dip above it (at 60 Hz: about +4 dB at 40-60 Hz, -2 dB at 150 Hz)
            if (s.lowBoost > 0.01f) out[n++] = shelf (fs, f * 1.4, 0.9, s.lowBoost * 1.5 * amt, false);
            if (s.lowAtten > 0.01f) out[n++] = shelf (fs, f * 2.5, 0.5, -s.lowAtten * 1.0 * amt, false);
            break;
        }
        case LowMid:  if (std::abs (s.lmGain) > 0.01f) out[n++] = peak (fs, s.lmFreq, propQ (s.lmGain), s.lmGain * amt); break;
        case HighMid: if (std::abs (s.hmGain) > 0.01f) out[n++] = peak (fs, s.hmFreq, propQ (s.hmGain), s.hmGain * amt); break;
        case Air:
        {
            const double f = airFreqs()[juce::jlimit (0, kAirSteps - 1, s.airFreq)];
            if (s.airBoost > 0.01f) out[n++] = shelf (fs, f, 1.25, s.airBoost * 1.5 * amt, true);
            if (s.airAtten > 0.01f) out[n++] = shelf (fs, f * 0.7, 0.55, -s.airAtten * 1.3 * amt, true);
            break;
        }
        default: break;
    }
    return n;
}
// LOW GUARD: what keeps the low end tight. Below 150 Hz (the LOW band, and LOW MID when it is set that low):
//   * no LIN: a linear-phase filter there rings before the kick and delays the bass; the band stays minimum phase
//   * no boost on the SIDE: bass added to the sides smears the low end and weakens the mono sum (a cut there, which makes
//     the low end more mono, and anything on MID, are left alone)
//   * notches as VERDICT allows them there: Q 8 at most, 4 dB each and 6 dB together for cuts, +4 dB for boosts
// The settings as they will sound: everything else draws and plays what this returns.
inline Settings guarded (const Settings& in)
{
    if (! in.lowGuard) return in;
    Settings s = in;
    constexpr double lowHz = verdict::kLowHz;
    for (int b : { (int) Low, (int) LowMid })
        if (b == Low || s.lmFreq < lowHz)
        {
            s.band[(size_t) b].lin = false;
            if (s.band[(size_t) b].target == SideOnly) { if (b == Low) s.lowBoost = 0; else s.lmGain = std::min (s.lmGain, 0.0f); }
        }
    double cuts = 0;
    for (auto& n : s.notch)
        if (n.on && n.freq < lowHz)
        {
            n.q = std::min (n.q, verdict::maxQAt (n.freq));
            n.gain = std::clamp (n.gain, -verdict::maxDepthAt (n.freq), 4.0f);
            if (n.gain < 0) cuts -= n.gain;
        }
    if (cuts > 6.0)
        for (auto& n : s.notch) if (n.on && n.freq < lowHz && n.gain < 0) n.gain = (float) (n.gain * 6.0 / cuts);
    return s;
}

inline double bandCentre (const Settings& s, int b)
{
    switch (b)
    {
        case Low:     return lowFreqs()[juce::jlimit (0, kLowSteps - 1, s.lowFreq)] * 1.2;
        case LowMid:  return s.lmFreq;
        case HighMid: return s.hmFreq;
        default:      return airFreqs()[juce::jlimit (0, kAirSteps - 1, s.airFreq)] * 0.8;
    }
}
inline bool bandActive (const Settings& s, int b)
{
    switch (b)
    {
        case Low:     return s.lowBoost > 0.01f || s.lowAtten > 0.01f;
        case LowMid:  return std::abs (s.lmGain) > 0.01f;
        case HighMid: return std::abs (s.hmGain) > 0.01f;
        default:      return s.airBoost > 0.01f || s.airAtten > 0.01f;
    }
}
inline bool onLane (int target, int lane) { return target == Both || (lane == 0 && target == MidOnly) || (lane == 1 && target == SideOnly); }

// the whole EQ's response on one lane (0 mid, 1 side), in dB, at its settings (DYN at full)
inline float responseDb (const Settings& asSet, int lane, double f, double fs = 96000.0, const float* ringNowDb = nullptr)
{
    const Settings s = guarded (asSet);
    double m = 1.0; Coef c[2];
    for (int b = 0; b < kBands; ++b)
        if (onLane (s.band[(size_t) b].target, lane))
        {
            const int n = bandCoefs (s, b, fs, 1.0f, c);
            for (int i = 0; i < n; ++i) m *= magnitude (c[i], fs, f);
        }
    for (int k = 0; k < kNotches; ++k)
    {
        const auto& nt = s.notch[(size_t) k];
        if (! nt.on) continue;
        // a ring notch is drawn at its depth right now (ringNowDb, when given), else at its deepest
        const float g = nt.isRing() ? (ringNowDb != nullptr ? -ringNowDb[k] : -std::min (-nt.gain, verdict::maxDepthAt (nt.freq))) : nt.gain;
        if (std::abs (g) > 1e-3f) m *= magnitude (peak (fs, nt.freq, nt.isRing() ? std::min (nt.q, verdict::maxQAt (nt.freq)) : nt.q, g), fs, f);
    }
    return (float) juce::Decibels::gainToDecibels (m, -60.0);
}

// ---- the circuit's curves (gentle: this is colour, not distortion). drive in dB.
inline float circuitCurve (int type, float x)
{
    switch (type)
    {
        case Iron:  return x / std::sqrt (1.0f + x * x);
        case Valve: { constexpr float b = 0.6f; const float t = std::tanh (b); return (std::tanh (x + b) - t) / (1.0f - t * t); }
        default:    return x;
    }
}

// ---- the engine
class Engine
{
public:
    void prepare (double rate, int maxBlock)
    {
        fs = rate; block = std::max (32, maxBlock);
        firN = 1; while (firN < (int) (fs * 0.17)) firN <<= 1;               // 8192 at 44.1 / 48 kHz
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        os->initProcessing ((size_t) block);
        juce::dsp::ProcessSpec spec { fs, (juce::uint32) block, 1 };
        for (auto& c : conv) { c.reset(); c.prepare (spec); }
        lanes.setSize (2, block);
        dryLen = firN + 1024 + block; dry.setSize (2, dryLen); dry.clear(); dryPos = 0;
        powerS.reset (fs, 0.03); powerS.setCurrentAndTargetValue (set.power ? 1.0f : 0.0f);
        inS.reset (fs, 0.03); inS.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (set.inDb));
        for (auto& v : dynEnvFast) v = 0; for (auto& v : dynEnvSlow) v = 0;
        linOn = false; linPrev = false;
        msIn = msOut = 1e-6f; autoG = 1;
        autoS.reset (fs, 0.08); autoS.setCurrentAndTargetValue (1.0f);
        outS.reset (fs, 0.03); outS.setCurrentAndTargetValue (1.0f); peakChange.prepare (fs);
        driveS.reset (fs, 0.03); driveS.setCurrentAndTargetValue (1.0f);
        for (auto& l : iir) for (auto& b : l) b.reset();
        for (auto& l : notchF) for (auto& b : l) b.reset();
        kDown = 1.0f - std::exp (-1.0f / (0.02f * (float) fs)); kUp = 1.0f - std::exp (-1.0f / (1.0f * (float) fs));
        recWait = (int) (0.01 * fs); learnLen = (int) (0.3 * fs);
        rings.prepare (fs); rings.guard.store (false); rings.midSide = true; ringSpec = verdict::CutSet(); for (auto& v : ringNowDb) v.store (0.0f);
        for (auto& l : det) for (auto& b : l) b.reset();
        for (auto& p : dcp) p = 0;
        os->reset();
        setSettings (set, true);
    }

    // the latency the host should compensate: the oversampler, plus half the FIR when a band is LIN
    int latency() const { return osLatency() + (linOn ? firN / 2 : 0); }
    int osLatency() const { return os ? (int) std::lround (os->getLatencyInSamples()) : 0; }
    bool linearActive() const { return linOn; }

    void setSettings (const Settings& asSet, bool force = false)
    {
        const Settings s = guarded (asSet);
        if (! sameSound (s, set)) guardRelearn();      // another sound: the peak guard learns its peaks again
        set = s;
        // the LIN bands (not DYN: a band that moves can't be a fixed FIR)
        bool anyLin = false;
        for (int b = 0; b < kBands; ++b) anyLin = anyLin || (s.band[(size_t) b].lin && ! s.band[(size_t) b].dyn);
        linOn = anyLin;
        juce::ignoreUnused (force);
        coefsDirty = true;
        outS.setTargetValue (juce::Decibels::decibelsToGain (s.outDb));
        inS.setTargetValue (juce::Decibels::decibelsToGain (s.inDb));
        powerS.setTargetValue (s.power ? 1.0f : 0.0f);
        driveS.setTargetValue (juce::Decibels::decibelsToGain (s.drive * 0.12f));   // up to +12 dB into the circuit
    }

    void process (float* l, float* r, int n)
    {
        for (int start = 0; start < n; start += block)
            run (l + start, r != nullptr ? r + start : nullptr, std::min (block, n - start));
    }

    // what the editor reads: input and output levels (RMS since the last read), and a scope of the output
    std::atomic<float> inSq { 0 }, outSq { 0 }; std::atomic<int> sqCount { 0 };
    static constexpr int kScope = 8192;
    std::array<float, kScope> scope {}; std::atomic<int> scopePos { 0 };
    std::array<std::atomic<float>, kBands> dynAmount {};   // how much each DYN band is acting (0..1)
    std::atomic<float> peakDb { 0 }; std::atomic<bool> peakOk { false };   // PEAK: how much higher ALLOY leaves the peaks over the loudness (last 10 s)

    // the LIN bands' FIR: built on the message thread (the processor's timer) whenever they change;
    // the convolution takes the new one over smoothly
    static juce::String linKey (const Settings& asSet)
    {
        const Settings s = guarded (asSet);
        juce::String k;
        for (int b = 0; b < kBands; ++b)
            if (s.band[(size_t) b].lin && ! s.band[(size_t) b].dyn)
                k << b << ':' << s.band[(size_t) b].target << ';';
        k << s.lowFreq << ',' << s.lowBoost << ',' << s.lowAtten << ',' << s.lmFreq << ',' << s.lmGain << ',' << s.hmFreq << ','
          << s.hmGain << ',' << s.airFreq << ',' << s.airBoost << ',' << s.airAtten;
        return k;
    }

    // one linear-phase FIR per lane from the LIN bands' magnitude (frequency sampling, windowed)
    void buildFir (const Settings& asSet)
    {
        const Settings from = guarded (asSet);
        firFor = from;
        for (int lane = 0; lane < 2; ++lane)
        {
            const int N = firN;
            std::vector<double> mag ((size_t) N / 2 + 1, 1.0);
            Coef c[2];
            for (int b = 0; b < kBands; ++b)
            {
                const auto& bs = firFor.band[(size_t) b];
                if (! bs.lin || bs.dyn || ! onLane (bs.target, lane)) continue;
                const int nc = bandCoefs (firFor, b, fs, 1.0f, c);
                for (int i = 0; i <= N / 2; ++i)
                    for (int j = 0; j < nc; ++j) mag[(size_t) i] *= magnitude (c[j], fs, std::max (1.0, i * fs / N));
            }
            juce::dsp::FFT fft ((int) std::lround (std::log2 (N)));
            std::vector<std::complex<float>> spec ((size_t) N), tim ((size_t) N);
            for (int i = 0; i <= N / 2; ++i) { spec[(size_t) i] = (float) mag[(size_t) i]; if (i > 0 && i < N / 2) spec[(size_t) (N - i)] = (float) mag[(size_t) i]; }
            fft.perform (spec.data(), tim.data(), true);
            juce::AudioBuffer<float> ir (1, N);
            for (int i = 0; i < N; ++i)
            {
                const int k = (i + N / 2) % N;                              // centre it: linear phase, delay N/2
                const double w = 0.42 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / (N - 1)) + 0.08 * std::cos (2 * juce::MathConstants<double>::twoPi * i / (N - 1));
                ir.setSample (0, i, tim[(size_t) k].real() * (float) w);
            }
            conv[(size_t) lane].loadImpulseResponse (std::move (ir), fs, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no,
                                                     juce::dsp::Convolution::Normalise::no);
        }
    }

private:
    void updateCoefs (int lane, int b, float amt)
    {
        Coef c[2];
        const int n = bandCoefs (set, b, fs, amt, c);
        auto& f = iir[(size_t) lane];
        for (int i = 0; i < 2; ++i) f[(size_t) b * 2 + (size_t) i].k = i < n ? c[i] : Coef {};
    }

    void runCircuit (int nch, int n)
    {
        juce::dsp::AudioBlock<float> blk (lanes.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
        auto up = os->processSamplesUp (blk);
        const int un = (int) up.getNumSamples();
        if (set.circuit != Clean)
            for (int i = 0; i < un; ++i)
            {
                const float g = i % 2 == 0 ? driveS.getNextValue() : driveS.getCurrentValue();
                for (int c = 0; c < nch; ++c)
                {
                    float* d = up.getChannelPointer ((size_t) c);
                    // driven in and mostly taken back out: the colour grows, the level stays about the same
                    float y = circuitCurve (set.circuit, d[i] * g) / g * std::pow (g, 0.4f);
                    // the valve's bias leaves a little DC: a very slow high-pass takes it out
                    dcp[(size_t) c] += 0.00002f * (y - dcp[(size_t) c]); y -= dcp[(size_t) c];
                    d[i] = y;
                }
            }
        else driveS.skip (n);
        os->processSamplesDown (blk);
    }

    void run (float* l, float* r, int n)
    {
        const int nch = r != nullptr ? 2 : 1;
        float* m = lanes.getWritePointer (0); float* sd = lanes.getWritePointer (1);
        double sIn = 0, sStaged = 0; float inPk = 0;
        for (int i = 0; i < n; ++i)
        {
            const float L = l[i], R = r != nullptr ? r[i] : l[i];
            // the untouched sound, kept for POWER off (read back at the same latency)
            dry.setSample (0, dryPos, L); dry.setSample (1, dryPos, R); dryPos = (dryPos + 1) % dryLen;
            sIn += 0.5 * ((double) L * L + (double) R * R);
            const float gi = inS.getNextValue();
            sStaged += 0.5 * ((double) L * L + (double) R * R) * gi * gi;
            inPk = std::max (inPk, std::max (std::abs (L), std::abs (R)) * gi);
            m[i] = 0.5f * (L + R) * gi; sd[i] = 0.5f * (L - R) * gi;
        }
        if (linOn != linPrev) { for (auto& c : conv) c.reset(); linPrev = linOn; }

        if (! set.post) runCircuit (nch, n);

        // the bands, in sub-blocks of 32 so DYN can move
        if (coefsDirty)
            for (int lane = 0; lane < nch; ++lane)
                for (int b = 0; b < kBands; ++b) updateCoefs (lane, b, 1.0f);
        for (int lane = 0; lane < nch; ++lane)
            for (int k = 0; k < kNotches; ++k)
            {
                const auto& nt = set.notch[(size_t) k];
                notchF[(size_t) lane][(size_t) k].k = nt.on && ! nt.isRing() ? peak (fs, nt.freq, nt.q, nt.gain) : Coef {};
            }
        coefsDirty = false;
        bool anyRing = false;
        {   // the ring notches, as cuts for VERDICT's cutter (when it rings: no parts of the song, no guard)
            verdict::CutSet cs;
            for (int k = 0; k < kNotches; ++k)
            {
                const auto& nt = set.notch[(size_t) k]; auto& c = cs.c[k];
                if (! nt.isRing()) continue;
                anyRing = true; c.on = true; c.freq = nt.freq; c.q = std::min (nt.q, verdict::maxQAt (nt.freq)); c.depthDb = std::min (-nt.gain, verdict::maxDepthAt (nt.freq)); c.mode = 0;
            }
            bool same = true;
            for (int k = 0; k < kNotches; ++k)
            {
                const auto& a = cs.c[k]; const auto& b = ringSpec.c[k];
                if (a.on != b.on || a.freq != b.freq || a.q != b.q || a.depthDb != b.depthDb) same = false;
            }
            if (! same) { ringSpec = cs; rings.setCuts (cs); }
        }
        float* lane[2] = { m, sd };
        for (int start = 0; start < n; start += 32)
        {
            const int len = std::min (32, n - start);
            for (int c = 0; c < nch; ++c)
            {
                for (int b = 0; b < kBands; ++b)
                {
                    const auto& bs = set.band[(size_t) b];
                    if (! onLane (bs.target, c) || ! bandActive (set, b)) continue;
                    if (bs.lin && ! bs.dyn) continue;                                  // in the FIR
                    if (bs.dyn)
                    {
                        // DYN: the band's level (a band-pass at its centre) against its own long-term average
                        auto& d = det[(size_t) c][(size_t) b];
                        d.k = bandPass (fs, bandCentre (set, b), 0.9);
                        // its power, smoothed over about 15 ms, against its own average over about 1.5 s
                        auto& pw = dynEnvFast[(size_t) c * kBands + (size_t) b]; auto& es = dynEnvSlow[(size_t) c * kBands + (size_t) b];
                        const double kp = 1.0 / (0.015 * fs);
                        for (int i = 0; i < len; ++i) { const double v = d.process (lane[c][start + i]); pw += kp * (v * v - pw); }
                        const double db = 10.0 * std::log10 (pw + 1e-12);
                        if (es < -200 || es == 0) es = db;
                        es += (len / (1.5 * fs)) * (db - es);
                        const float amt = (float) juce::jlimit (0.0, 1.0, (db - es + 1.5) / 7.0);
                        dynAmount[(size_t) b].store (amt);
                        updateCoefs (c, b, amt);
                    }
                    auto& f = iir[(size_t) c];
                    for (int j = 0; j < 2; ++j)
                    {
                        auto& bq = f[(size_t) b * 2 + (size_t) j];
                        if (bq.k.b0 == 1 && bq.k.b1 == 0 && bq.k.a1 == 0 && bq.k.b2 == 0) continue;
                        for (int i = 0; i < len; ++i) lane[c][start + i] = bq.process (lane[c][start + i]);
                    }
                }
                for (int k = 0; k < kNotches; ++k)
                    if (set.notch[(size_t) k].on)
                    {
                        auto& bq = notchF[(size_t) c][(size_t) k];
                        for (int i = 0; i < len; ++i) lane[c][start + i] = bq.process (lane[c][start + i]);
                    }
            }
        }

        // the ring notches: on mid and side together (the cutter listens to mid), after the bands and the static notches
        if (anyRing || rings.anythingOn())
        {
            rings.process (m, sd, n, -1.0);
            for (int k = 0; k < kNotches; ++k) ringNowDb[(size_t) k].store (set.notch[(size_t) k].isRing() ? -rings.meters.cutDb[k].load (std::memory_order_relaxed) : 0.0f, std::memory_order_relaxed);
        }
        else for (auto& v : ringNowDb) v.store (0.0f, std::memory_order_relaxed);

        if (set.post) runCircuit (nch, n);

        // the linear-phase bands
        if (linOn)
            for (int c = 0; c < 2; ++c)
            {
                if (c == 1 && nch == 1) break;
                juce::dsp::AudioBlock<float> b (&lane[c], 1, (size_t) n);
                juce::dsp::ProcessContextReplacing<float> ctx (b);
                conv[(size_t) c].process (ctx);
            }

        // back to L/R, AUTO GAIN, PEAK GUARD, OUTPUT
        double sOut = 0;
        // the peak guard: the loudest peak so far of what came in (after INPUT) and of what would go out (before OUTPUT);
        // the output is turned down by their ratio, one steady trim, in 20 ms, back up over a second
        if (inPk > pkIn) { if (inPk > pkIn * 1.006f) sinceNew = 0; pkIn = inPk; }
        for (int i = 0; i < n; ++i)
        {
            const float L = m[i] + (nch == 2 ? sd[i] : 0.0f), R = m[i] - (nch == 2 ? sd[i] : 0.0f);
            sOut += 0.5 * ((double) L * L + (double) R * R);
            {   // PEAK: the untouched sound (at the same latency) against ALLOY's, before AUTO GAIN, PEAK GUARD and OUTPUT
                const int rd0 = ((dryPos - n + i - latency()) % dryLen + dryLen) % dryLen;
                peakChange.push (dry.getSample (0, rd0), dry.getSample (1, rd0), L, R);
            }
            const float a = autoS.getNextValue();
            {
                const float ay = std::max (std::abs (L * a), std::abs (R * a));
                if (ay > pkOut) { if (ay > pkOut * 1.006f) sinceNew = 0; pkOut = ay; }
                if (ay > 1e-5f) ++heardSince;
                ++sinceNew;
                if ((i & 15) == 0 && sinceNew > recWait && heardSince > learnLen && pkOut > 0 && pkIn > 0)
                    guardTarget = std::clamp (pkIn / pkOut, kGuardFloor, 1.0f);
                const float t = set.peakGuard ? guardTarget : 1.0f;
                if (guardA != t) { guardA += (t < guardA ? kDown : kUp) * (t - guardA); if (std::abs (guardA - t) < 1e-6f) guardA = t; }
            }
            const float g = a * guardA * outS.getNextValue();      // (guardA 1: exactly what 1.0 did)
            const float pw = powerS.getNextValue();
            float oL = L * g, oR = R * g;
            if (pw < 1.0f)
            {
                const int rd = ((dryPos - n + i - latency()) % dryLen + dryLen) % dryLen;
                oL = dry.getSample (0, rd) + pw * (oL - dry.getSample (0, rd));
                oR = dry.getSample (1, rd) + pw * (oR - dry.getSample (1, rd));
            }
            l[i] = oL; if (r != nullptr) r[i] = oR;
        }
        { bool ok = false; const double d = peakChange.change (ok); peakDb.store ((float) d); peakOk.store (ok); }
        if (set.autoGain)
        {
            const float k = 1.0f - std::exp (-(float) n / (0.6f * (float) fs));
            msIn += k * ((float) (sIn / n) - msIn); msOut += k * ((float) (sOut / n) - msOut);
            if (msIn > 1e-9f && msOut > 1e-9f) autoG = juce::jlimit (0.125f, 8.0f, std::sqrt (msIn / msOut));
            autoS.setTargetValue (autoG);
        }
        else autoS.setTargetValue (1.0f);

        // meters and the scope
        double o = 0;
        int p = scopePos.load();
        for (int i = 0; i < n; ++i)
        {
            const float v = 0.5f * (l[i] + (r != nullptr ? r[i] : l[i]));
            o += 0.5 * ((double) l[i] * l[i] + (r != nullptr ? (double) r[i] * r[i] : (double) l[i] * l[i]));
            scope[(size_t) p] = v; p = (p + 1) & (kScope - 1);
        }
        scopePos.store (p);
        inSq.store (inSq.load() + (float) sStaged); outSq.store (outSq.load() + (float) o); sqCount.store (sqCount.load() + n);
    }

public:
    // PEAK GUARD: what it has learned, kept with the project so a reopened project or a bounce starts where it was
    float guardTrimDb() const { return 20.0f * std::log10 (std::max (1e-6f, set.peakGuard ? guardTarget : 1.0f)); }
    struct GuardMemory { float in = 0, out = 0, trim = 1; };
    GuardMemory guardMemory() const { return { pkIn, pkOut, guardTarget }; }
    void setGuardMemory (GuardMemory g)
    {
        pkIn = std::clamp (g.in, 0.0f, 100.0f); pkOut = std::clamp (g.out, 0.0f, 100.0f);
        guardTarget = guardA = std::clamp (g.trim, kGuardFloor, 1.0f); heardSince = learnLen + 1; sinceNew = recWait + 1;
    }
    void guardRelearn() { pkIn = pkOut = 0; heardSince = 0; }      // (keeps the trim it has until it has heard enough again)
    static bool sameSound (const Settings& a, const Settings& b)
    {   // everything before OUTPUT that changes the level of the peaks
        if (a.lowFreq != b.lowFreq || a.lowBoost != b.lowBoost || a.lowAtten != b.lowAtten || a.lmFreq != b.lmFreq || a.lmGain != b.lmGain
            || a.hmFreq != b.hmFreq || a.hmGain != b.hmGain || a.airFreq != b.airFreq || a.airBoost != b.airBoost || a.airAtten != b.airAtten
            || a.circuit != b.circuit || a.drive != b.drive || a.post != b.post || a.autoGain != b.autoGain || a.inDb != b.inDb || a.lowGuard != b.lowGuard) return false;
        for (int k = 0; k < kBands; ++k) { const auto &x = a.band[(size_t) k], &y = b.band[(size_t) k]; if (x.dyn != y.dyn || x.target != y.target || x.lin != y.lin) return false; }
        for (int k = 0; k < kNotches; ++k)
        {
            const auto &x = a.notch[(size_t) k], &y = b.notch[(size_t) k];
            if (x.on != y.on || (x.on && (x.freq != y.freq || x.gain != y.gain || x.q != y.q || x.ring != y.ring))) return false;
        }
        return true;
    }
private:
    static constexpr float kGuardFloor = 0.25f;     // -12 dB at most
    nd::PeakChange peakChange;
    float pkIn = 0, pkOut = 0, guardA = 1, guardTarget = 1, kDown = 0, kUp = 0;
    int sinceNew = 0, heardSince = 0, recWait = 480, learnLen = 14400;
    double fs = 48000; int block = 512, firN = 8192;
    Settings set, firFor;
    bool coefsDirty = true, linOn = false, linPrev = false;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::array<juce::dsp::Convolution, 2> conv;
    juce::AudioBuffer<float> lanes, dry;
    int dryLen = 1, dryPos = 0;
    std::array<std::array<Biquad, kBands * 2>, 2> iir;
    std::array<std::array<Biquad, kNotches>, 2> notchF;
public:
    std::array<std::atomic<float>, kNotches> ringNowDb {};      // how deep each ring notch cuts right now (positive dB)
private:
    verdict::Cutter rings; verdict::CutSet ringSpec;
    std::array<std::array<Biquad, kBands>, 2> det;
    std::array<double, kBands * 2> dynEnvFast {}, dynEnvSlow {};
    std::array<float, 2> dcp {};
    float msIn = 1e-6f, msOut = 1e-6f, autoG = 1;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> autoS, outS, driveS, inS;
    juce::SmoothedValue<float> powerS;
};

}
