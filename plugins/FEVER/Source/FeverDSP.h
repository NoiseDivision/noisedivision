#pragma once
// FEVER: analog saturation. Five circuits, one TEMPERATURE knob.
//
//   input -> [M/S] -> LOW CUT (+BUMP) -> TILT -> oversample -> HEAT BAND split
//         -> the band: drive -> circuit -> AUTO gain;  outside the band: untouched  -> downsample
//         -> HIGH CUT (6 or 30 dB/oct) -> OUTPUT -> MIX with the dry signal -> [L/R]
//
// TEMPERATURE is gentle for most of its travel (warmth, a few harmonics: the sound stays clean) and only
// gets heavy towards 100 %. The drive is taken back out up to unity, so low settings never get louder.
//
// The circuits (all run oversampled, 2x / 4x / 8x):
//   TAPE     smooth and symmetric; the top end softens the harder it is driven
//   IRON     a transformer: the lows reach saturation first, the top stays open
//   GERM     a germanium stage: asymmetric and soft, weighty lows and focused mids
//   TRIODE   even harmonics; loud hits shift the bias, so they bloom (the "punch")
//   PENTODE  a harder, symmetric knee: odd harmonics, it cuts through
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace fv
{
enum Style { Tape, Iron, Germ, Triode, Pentode, kStyles };
inline const char* styleName (int s)
{
    static const char* n[] = { "TAPE", "IRON", "GERM", "TRIODE", "PENTODE" };
    return n[juce::jlimit (0, kStyles - 1, s)];
}
enum Channels { Stereo, MidSide, MidOnly };

struct Settings
{
    int style = Tape;
    float temperature = 30.0f;     // 0..100 %
    float lowCut = 10.0f;          // Hz, 10 = off
    bool bump = false;
    float tiltDb = 0.0f;           // -6 dark .. +6 bright
    float highCut = 22000.0f;      // Hz, 22000 = off
    bool steep = false;
    float mix = 1.0f;
    float outDb = 0.0f;
    bool autoGain = true;
    int channels = Stereo;
    int oversampling = 1;          // 0: 2x, 1: 4x, 2: 8x
    bool delta = false;
    float bandLo = 20.0f;          // HEAT BAND: only between these gets the heat (20 / 20000 = everything)
    float bandHi = 20000.0f;
};
constexpr float kBandMin = 20.0f, kBandMax = 20000.0f;

// the gain into the circuit, in dB: a slow climb (warmth) that turns steep near the top (distortion).
//   0 % -8 dB · 30 % -3.7 · 50 % 0 · 70 % +4.6 · 85 % +10 · 100 % +22
inline float driveDb (float temperature)
{
    const float u = juce::jlimit (0.0f, 1.0f, temperature * 0.01f);
    return -8.0f + 18.0f * std::pow (u, 1.2f) + 12.0f * std::pow (u, 8.0f);
}
inline float driveDb (const Settings& s) { return driveDb (s.temperature); }
constexpr float kBaseDb = -8.0f;

// ---- the circuits' curves, without memory. bias: TRIODE's operating point (0.3 at rest)
inline float curve (int style, float x, float bias = 0.3f)
{
    switch (style)
    {
        case Tape:    return std::tanh (x + 0.04f) - std::tanh (0.04f);
        case Iron:    return x / std::sqrt (1.0f + x * x);
        case Germ:    return x >= 0.0f ? (1.0f - std::exp (-1.15f * x)) / 1.15f : -(1.0f - std::exp (0.85f * x)) / 0.85f;
        case Triode:
        {
            const float t = std::tanh (bias);
            return (std::tanh (x + bias) - t) / (1.0f - t * t);
        }
        case Pentode: { const float a = std::abs (x); return x / std::sqrt (std::sqrt (1.0f + a * a * a * a)); }
        default:      return x;
    }
}

// harmonics 1..n of a sine of amplitude amp through a style's curve, in dB relative to the 1st (for the display)
inline void harmonics (int style, float amp, std::array<float, 10>& db)
{
    constexpr int N = 256;
    std::array<float, N> y {};
    double mean = 0;
    for (int i = 0; i < N; ++i) { y[(size_t) i] = curve (style, amp * std::sin (juce::MathConstants<float>::twoPi * i / N)); mean += y[(size_t) i]; }
    mean /= N;
    std::array<double, 11> mag {};
    for (int h = 1; h <= 10; ++h)
    {
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i)
        {
            const double ph = juce::MathConstants<double>::twoPi * h * i / N;
            re += (y[(size_t) i] - mean) * std::cos (ph); im += (y[(size_t) i] - mean) * std::sin (ph);
        }
        mag[(size_t) h] = std::sqrt (re * re + im * im);
    }
    for (int h = 1; h <= 10; ++h)
        db[(size_t) h - 1] = (float) juce::Decibels::gainToDecibels (mag[(size_t) h] / std::max (1e-12, mag[1]), -140.0);
}

// ---- small filters
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0); }
    void highPass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowPass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void shelf (double fs, double f, double db, bool high)
    {
        const double A = std::pow (10.0, db / 40), w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;   // slope 1
        if (high) set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                       (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else      set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                       (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
};
struct OnePole
{
    float a = 0, z = 0;
    void setLowPass (double fs, double f) { a = (float) std::exp (-juce::MathConstants<double>::twoPi * std::min (f, fs * 0.49) / fs); }
    float lp (float x) { z = x + a * (z - x); return z; }
    void reset() { z = 0; }
};

// ---- what LOW CUT (+BUMP), TILT and HIGH CUT do to each frequency, in dB (the display draws it)
inline float responseDb (const Settings& s, float f, double fs = 96000.0)
{
    using C = std::complex<double>;
    const C z1 = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / fs), z2 = z1 * z1;
    auto bq = [&] (const Biquad& b) { return (C (b.b0) + C (b.b1) * z1 + C (b.b2) * z2) / (C (1.0) + C (b.a1) * z1 + C (b.a2) * z2); };
    C h (1.0);
    Biquad t;
    if (s.lowCut > 10.5f) { t.highPass (fs, juce::jlimit (10.0f, 2000.0f, s.lowCut), s.bump ? 1.6 : 0.707); h *= bq (t); }
    if (std::abs (s.tiltDb) > 0.05f)
    {
        t.shelf (fs, 250.0, -s.tiltDb * 0.5, false); h *= bq (t);
        t.shelf (fs, 2500.0, s.tiltDb * 0.5, true); h *= bq (t);
    }
    if (s.highCut < 21000.0f)
    {
        OnePole p; p.setLowPass (fs, s.highCut);
        h *= C (1.0 - p.a) / (C (1.0) - C (p.a) * z1);
        if (s.steep) { t.lowPass (fs, s.highCut, 0.618); h *= bq (t); t.lowPass (fs, s.highCut, 1.618); h *= bq (t); }
    }
    return (float) juce::Decibels::gainToDecibels (std::abs (h), -60.0);
}

// ---- one channel of a circuit, at the oversampled rate (keeps what the circuit remembers)
struct Circuit
{
    double fs = 192000;
    OnePole tapeLp, ironLow, germLp;
    float env = 0, envA = 0, envR = 0; unsigned tick = 0;
    void prepare (double rate)
    {
        fs = rate;
        ironLow.setLowPass (fs, 140.0);
        germLp.setLowPass (fs, 15000.0);
        envA = (float) std::exp (-1.0 / (0.001 * fs));
        envR = (float) std::exp (-1.0 / (0.080 * fs));
        reset();
    }
    void reset() { tapeLp.reset(); ironLow.reset(); germLp.reset(); env = 0; tick = 0; tapeLp.setLowPass (fs, std::min (fs * 0.45, 60000.0)); }

    float process (int style, float x)
    {
        const float a = std::abs (x);
        env = a > env ? a + envA * (env - a) : a + envR * (env - a);
        switch (style)
        {
            case Tape:
            {
                // driven harder, the top rolls off: open at rest, down to about 9 kHz
                if ((++tick & 15) == 0)       // the cutoff follows the level; updated every 16 samples
                {
                    const float hot = juce::jlimit (0.0f, 1.0f, (env - 0.4f) * 0.6f);
                    const double open = std::min (fs * 0.45, 60000.0);   // at rest: out of the way (no phase shift in the audio band)
                    tapeLp.setLowPass (fs, open - (open - 9000.0) * hot);
                }
                return tapeLp.lp (curve (Tape, x));
            }
            case Iron:
            {
                // the lows are pushed harder into the core than the rest, then taken back out
                const float l = ironLow.lp (x);
                return curve (Iron, x + 0.8f * l) - 0.8f * curve (Iron, l);
            }
            case Germ:    return germLp.lp (curve (Germ, x));
            case Triode:  return curve (Triode, x, 0.3f + 0.35f * std::min (env, 2.0f) * 0.5f);
            case Pentode: return curve (Pentode, x);
            default:      return x;
        }
    }
};

// ---- the whole engine (stereo)
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate; block = std::max (1, maxBlock);
        for (int i = 0; i < 3; ++i)
        {
            os[(size_t) i] = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (i + 1),
                                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            os[(size_t) i]->initProcessing ((size_t) block);
            // the dry signal goes through an identical pair of filters (with nothing between), so it lines up
            // with the processed one exactly, phase included: MIX and DELTA stay clean at every setting
            dryOs[(size_t) i] = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (i + 1),
                                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            dryOs[(size_t) i]->initProcessing ((size_t) block);
        }
        circuitRate = 0;
        prepareRate (4);
        work.setSize (2, block);
        dry.setSize (2, block);
        reset();
        set = {};
        coeffsFor = {}; coeffsFor.lowCut = -1;
        updateFilters (set);
        msIn = msOut = 1e-6f; autoG = 1.0f;
        drive.reset (fs, 0.03); outG.reset (fs, 0.03); mixS.reset (fs, 0.03); autoS.reset (fs, 0.05);
        drive.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (driveDb (set)));
        gBuf.assign ((size_t) block, 1.0f); aBuf.assign ((size_t) block, 1.0f);
        outG.setCurrentAndTargetValue (1.0f); mixS.setCurrentAndTargetValue (1.0f); autoS.setCurrentAndTargetValue (1.0f);
    }
    void reset()
    {
        for (auto& o : os) if (o) o->reset();
        for (auto& o : dryOs) if (o) o->reset();
        for (auto& c : circuits) c.reset();
        for (auto& b : pre) b.reset();
        for (auto& b : tilt) b.reset();
        for (auto& b : post) b.reset();
        for (auto& p : postPole) p.reset();
        for (auto& p : dc) p.reset();
        for (auto& b : bandHp) b.reset();
        for (auto& b : bandLp) b.reset();
    }
    int latency() const { return os[(size_t) set.oversampling] ? (int) std::lround (os[(size_t) set.oversampling]->getLatencyInSamples()) : 0; }
    static int latencyFor (const juce::dsp::Oversampling<float>* o) { return o ? (int) std::lround (o->getLatencyInSamples()) : 0; }

    void setSettings (const Settings& s)
    {
        if (s.oversampling != set.oversampling) { os[(size_t) s.oversampling]->reset(); dryOs[(size_t) s.oversampling]->reset(); }
        set = s;
        prepareRate (1 << (set.oversampling + 1));
        updateFilters (set);
        drive.setTargetValue (juce::Decibels::decibelsToGain (driveDb (set)));
        outG.setTargetValue (juce::Decibels::decibelsToGain (set.outDb));
        mixS.setTargetValue (set.mix);
    }

    // l, r: the block, in place. r may be null (mono)
    void process (float* l, float* r, int n)
    {
        for (int start = 0; start < n; start += block)
        {
            const int m = std::min (block, n - start);
            run (l + start, r != nullptr ? r + start : nullptr, m);
        }
    }

    std::atomic<float> drivePeak { 0.0f };   // the highest level into the circuit since the editor last read it

private:
    void prepareRate (int rate)
    {
        if (rate == circuitRate) return;
        circuitRate = rate;
        for (auto& c : circuits) c.prepare (fs * rate);
        for (auto& p : dcOs) { p.setLowPass (fs * rate, 8.0); p.reset(); }
        bandFor = -1;   // the band's filters run at the circuit's rate: redo them
        updateBand (set);
    }
    void updateBand (const Settings& s)
    {
        const float key = s.bandLo * 100000.0f + s.bandHi + (float) circuitRate * 1e-3f;
        if (key == bandFor) return;
        bandFor = key;
        const double r = fs * circuitRate;
        bandLoOn = s.bandLo > kBandMin + 0.5f;
        bandHiOn = s.bandHi < kBandMax - 0.5f && s.bandHi < fs * 0.45;
        for (auto& b : bandHp) b.highPass (r, juce::jlimit ((double) kBandMin, fs * 0.45, (double) s.bandLo), 0.7071);
        for (auto& b : bandLp) b.lowPass (r, juce::jlimit ((double) kBandMin, fs * 0.45, (double) s.bandHi), 0.7071);
    }
    void updateFilters (const Settings& s)
    {
        updateBand (s);
        if (s.lowCut == coeffsFor.lowCut && s.bump == coeffsFor.bump && s.tiltDb == coeffsFor.tiltDb
            && s.highCut == coeffsFor.highCut && s.steep == coeffsFor.steep) return;
        coeffsFor = s;
        lowOn = s.lowCut > 10.5f;
        for (auto& b : pre) b.highPass (fs, juce::jlimit (10.0f, 2000.0f, s.lowCut), s.bump ? 1.6 : 0.707);   // BUMP: a resonant peak at the cut, like tape's head bump
        tiltOn = std::abs (s.tiltDb) > 0.05f;
        for (int c = 0; c < 2; ++c)
        {
            tilt[(size_t) c * 2].shelf (fs, 250.0, -s.tiltDb * 0.5, false);
            tilt[(size_t) c * 2 + 1].shelf (fs, 2500.0, s.tiltDb * 0.5, true);
        }
        highOn = s.highCut < std::min (21000.0, fs * 0.45);
        const double hc = std::min ((double) s.highCut, fs * 0.45);
        for (int c = 0; c < 2; ++c)
        {
            postPole[(size_t) c].setLowPass (fs, hc);
            post[(size_t) c * 2].lowPass (fs, hc, 0.618);       // 5th-order Butterworth with the pole: 30 dB/oct
            post[(size_t) c * 2 + 1].lowPass (fs, hc, 1.618);
        }
        for (auto& p : dc) p.setLowPass (fs, 8.0);
    }

    void run (float* l, float* r, int n)
    {
        const int nch = r != nullptr ? 2 : 1;
        float* ch[2] = { work.getWritePointer (0), work.getWritePointer (1) };
        // keep the dry signal (delayed later), split into lanes (L/R or M/S)
        for (int i = 0; i < n; ++i)
        {
            const float L = l[i], R = r != nullptr ? r[i] : l[i];
            dry.setSample (0, i, L); dry.setSample (1, i, R);
            if (set.channels != Stereo && nch == 2) { ch[0][i] = 0.5f * (L + R); ch[1][i] = 0.5f * (L - R); }
            else { ch[0][i] = L; ch[1][i] = R; }
        }
        // before the heat: LOW CUT, TILT (on the whole signal, like a console's EQ before the circuit)
        for (int c = 0; c < nch; ++c)
        {
            const bool shaped = ! (set.channels == MidOnly && c == 1 && nch == 2);
            if (! shaped) continue;
            for (int i = 0; i < n; ++i)
            {
                float x = ch[c][i];
                if (lowOn) x = pre[(size_t) c].process (x);
                if (tiltOn) x = tilt[(size_t) c * 2 + 1].process (tilt[(size_t) c * 2].process (x));
                ch[c][i] = x;
            }
        }
        // the drive and AUTO, per sample (smoothed)
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            gBuf[(size_t) i] = drive.getNextValue();
            aBuf[(size_t) i] = autoS.getNextValue();
            for (int c = 0; c < nch; ++c) peak = std::max (peak, std::abs (ch[c][i]) * gBuf[(size_t) i]);
        }
        if (peak > drivePeak.load()) drivePeak.store (peak);

        // the heat, oversampled: only the HEAT BAND goes through the circuit; the rest (signal minus band)
        // is added back untouched, so with nothing in between the two add up to the input exactly
        auto& o = *os[(size_t) set.oversampling];
        juce::dsp::AudioBlock<float> blk (work.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = o.processSamplesUp (blk);
        const int un = (int) up.getNumSamples(), f = std::max (1, un / std::max (1, n));
        float sumIn = 0, sumOut = 0;
        for (int c = 0; c < nch; ++c)
        {
            if (set.channels == MidOnly && c == 1 && nch == 2) continue;
            float* d = up.getChannelPointer ((size_t) c);
            auto& circ = circuits[(size_t) c];
            auto& hp = bandHp[(size_t) c]; auto& lp = bandLp[(size_t) c]; auto& dcp = dcOs[(size_t) c];
            for (int i = 0; i < un; ++i)
            {
                const float x = d[i];
                float b = x;
                if (bandLoOn) b = hp.process (b);
                if (bandHiOn) b = lp.process (b);
                const float g = gBuf[(size_t) std::min (n - 1, i / f)];
                // driven in, through the circuit, the drive taken back out (never more than unity: low
                // TEMPERATURE adds harmonics without changing the level; high TEMPERATURE compresses)
                float y = circ.process (set.style, b * g) / std::min (g, 1.0f);
                y -= dcp.lp (y);                                    // the circuits' bias leaves a little DC
                sumIn += b * b; sumOut += y * y;
                d[i] = aBuf[(size_t) std::min (n - 1, i / f)] * y + (x - b);
            }
        }
        o.processSamplesDown (blk);

        // after the heat: HIGH CUT
        for (int c = 0; c < nch; ++c)
        {
            if (set.channels == MidOnly && c == 1 && nch == 2) continue;
            if (! highOn) continue;
            for (int i = 0; i < n; ++i)
            {
                float y = postPole[(size_t) c].lp (ch[c][i]);
                if (set.steep) y = post[(size_t) c * 2 + 1].process (post[(size_t) c * 2].process (y));
                ch[c][i] = y;
            }
        }
        // AUTO: the heated band comes out at the level it went in (slow RMS, about 0.3 s), so TEMPERATURE
        // changes the colour, not the volume
        if (set.autoGain)
        {
            const float k = 1.0f - std::exp (-(float) n / (0.3f * (float) fs));
            msIn += k * (sumIn / (float) un - msIn);
            msOut += k * (sumOut / (float) un - msOut);
            if (msIn > 1e-9f && msOut > 1e-9f)
                autoG = juce::jlimit (0.06f, 16.0f, std::sqrt (msIn / msOut));
            autoS.setTargetValue (autoG);
        }
        else autoS.setTargetValue (1.0f);

        // the dry signal, through the same oversampling filters
        {
            juce::dsp::AudioBlock<float> db (dry.getArrayOfWritePointers(), 2, (size_t) n);
            auto& dO = *dryOs[(size_t) set.oversampling];
            dO.processSamplesUp (db); dO.processSamplesDown (db);
        }
        // back to L/R, OUTPUT, MIX with the dry signal, DELTA
        for (int i = 0; i < n; ++i)
        {
            const float go = outG.getNextValue(), mx = mixS.getNextValue();
            float a = ch[0][i], b = ch[1][i];
            if (set.channels == MidOnly && nch == 2) b = ch[1][i];                          // the side lane: untouched
            float L = a, R = b;
            if (set.channels != Stereo && nch == 2) { L = a + b; R = a - b; }
            L *= go; R *= go;
            const float dL = dry.getSample (0, i), dR = dry.getSample (1, i);
            float oL = dL + mx * (L - dL), oR = dR + mx * (R - dR);
            if (set.delta) { oL -= dL; oR -= dR; }
            l[i] = oL;
            if (r != nullptr) r[i] = oR;
        }
    }

    double fs = 48000; int block = 512;
    Settings set, coeffsFor;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os, dryOs;
    std::array<Circuit, 2> circuits;
    int circuitRate = 4;
    std::array<Biquad, 2> pre;
    std::array<Biquad, 4> tilt, post;
    std::array<OnePole, 2> postPole, dc, dcOs;
    std::array<Biquad, 2> bandHp, bandLp;
    bool lowOn = false, tiltOn = false, highOn = false, bandLoOn = false, bandHiOn = false;
    float bandFor = -1;
    std::vector<float> gBuf, aBuf;
    juce::AudioBuffer<float> work, dry;
    float msIn = 1e-6f, msOut = 1e-6f, autoG = 1.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> drive, outG, autoS;
    juce::SmoothedValue<float> mixS;
};
}
