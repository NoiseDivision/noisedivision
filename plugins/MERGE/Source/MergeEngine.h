#pragma once
// MERGE: fuses up to 8 drum samples into one hit, offline (when something changes), so it can be exact.
//
// With REACT on:
//   1. ALIGN    every layer's attack is lined up with the lead's, to a fraction of a sample
//               (onset, then a cross-correlation of the low end around the attack). Polarity
//               is flipped where that keeps more energy (Ø inverts the choice).
//   2. CATALYST in the bands where layers overlap, each layer's phase is rotated toward the lead's.
//               No delay is added, so the attack stays sharp.
//   3. FOCUS    each band (BODY, PUNCH, CRACK, AIR) can be owned by one layer; the others are
//               turned down there, so they stop masking each other. Zero-phase crossovers.
//   4. SHAPE    per band ATTACK and SUSTAIN (a transient shaper on the merged hit).
//   5. MASTER   ATTACK / PUMP / SUSTAIN / SPEED on the whole sound (a transient shaper; with REACT off too).
//   6. TAIL, OUTPUT, then CLIP (a 4x oversampled soft or hard clipper at a ceiling).
// With REACT off, the layers are simply stacked from their starts (what a DAW would do): for comparing.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <complex>
#include <vector>
#include <cstdio>
#include <cstdlib>

namespace mg
{
constexpr int kMaxLayers = 8, kBands = 4;
inline const char* bandName (int b) { static const char* n[] = { "BODY", "PUNCH", "CRACK", "AIR" }; return n[juce::jlimit (0, 3, b)]; }

struct Layer
{
    juce::String path, sym;
    juce::AudioBuffer<float> audio;     // as loaded (stereo)
    double rate = 48000.0;
    float gainDb = 0.0f, nudgeMs = 0.0f, tune = 0.0f;
    bool flipInvert = false, mute = false;
};

struct Settings
{
    bool react = true;
    float catalyst = 0.8f, focus = 0.6f, tailMs = 3000.0f, outDb = 0.0f;
    std::array<float, 3> xover { 180.0f, 1200.0f, 6500.0f };
    std::array<juce::uint32, kBands> owner {};              // which layers own each band (bit k: layer k); 0: every layer
    std::array<float, kBands> attack {}, sustain {};        // dB
    float mAttack = 0.0f, mPump = 0.0f, mSustain = 0.0f;   // the master shaper (whole sound), dB
    float mSpeed = 50.0f;                                   // 0 slow .. 100 fast
    bool clip = false; float clipDb = 0.0f, clipSoft = 0.3f; // the clipper, after OUTPUT
    int key = -1;                                           // tune the compound to this note (0 C .. 11 B), -1: as it is
    int lead = 0;
};

struct LayerInfo
{
    float offsetMs = 0.0f;      // where the layer was moved, relative to its raw position
    bool flipped = false, active = false;
    std::vector<float> wave;    // the processed layer in the view window (kWavePoints)
    std::vector<float> spectrum;// dB, kSpecPoints from 20 Hz to 20 kHz
};

constexpr int kWavePoints = 420, kSpecPoints = 160;

struct Result
{
    juce::AudioBuffer<float> audio;
    double rate = 48000.0;
    std::vector<LayerInfo> layers;
    std::vector<float> wave, spectrum;
    float cohRaw = 0, cohReact = 0;
    std::array<float, kBands> bandRaw {}, bandReact {};
    float peakDb = -100.0f, viewMs = 250.0f, lengthMs = 0.0f;
    float shavedDb = 0.0f;      // how far the peaks went over the clipper's ceiling (0: untouched)
    float rmsDb = -100.0f, crestDb = 0.0f;   // the first 100 ms after the attack (the hit), and peak over it
    float pitchHz = 0.0f;       // the compound's own pitch (its strongest low partial), 0: none clear
    float tunedSemis = 0.0f;    // how far KEY moved it
    int lead = -1, active = 0;
    float onsetMs = 0.0f;       // the attack, in the compound (the T0 line)
};

// ---- helpers
using cpx = std::complex<float>;

inline int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

inline void fft (std::vector<cpx>& d, bool inverse)
{
    const int n = (int) d.size(), order = juce::roundToInt (std::log2 ((double) n));
    juce::dsp::FFT f (order);
    std::vector<cpx> out ((size_t) n);
    f.perform (d.data(), out.data(), inverse);       // JUCE's inverse divides by n
    d.swap (out);
}

// a resampled copy (tune and sample rate), stereo
inline juce::AudioBuffer<float> prepare (const Layer& l, double rate, double maxSeconds)
{
    const double ratio = l.rate / rate * std::pow (2.0, l.tune / 12.0);   // input samples per output sample
    const int inN = l.audio.getNumSamples();
    const int outN = juce::jmin ((int) (inN / ratio), (int) (maxSeconds * rate));
    juce::AudioBuffer<float> out (2, juce::jmax (1, outN));
    out.clear();
    for (int c = 0; c < 2; ++c)
    {
        const float* src = l.audio.getReadPointer (juce::jmin (c, l.audio.getNumChannels() - 1));
        float* dst = out.getWritePointer (c);
        if (std::abs (ratio - 1.0) < 1e-9) { std::copy (src, src + juce::jmin (inN, outN), dst); continue; }
        // windowed-sinc (8 taps each side); when shrinking, the kernel widens to filter
        const double cut = juce::jmin (1.0, 1.0 / ratio);
        const int taps = (int) std::ceil (8.0 / cut);
        for (int i = 0; i < outN; ++i)
        {
            const double pos = i * ratio; const int base = (int) pos; const double frac = pos - base;
            double acc = 0, wsum = 0;
            for (int k = -taps + 1; k <= taps; ++k)
            {
                const int idx = base + k; if (idx < 0 || idx >= inN) continue;
                const double x = (k - frac) * cut;
                const double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                const double w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (k - frac) / taps);
                acc += src[idx] * s * w; wsum += s * w;
            }
            dst[i] = (float) (wsum > 1e-9 ? acc / wsum : 0.0);
        }
    }
    return out;
}

inline std::vector<float> monoOf (const juce::AudioBuffer<float>& b)
{
    std::vector<float> m ((size_t) b.getNumSamples());
    for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
    return m;
}

// the attack: the first sample clearly above the silence before it (2 % of the peak, or 4x the noise floor
// of the first millisecond when a sample starts with noise)
inline double onsetOf (const std::vector<float>& m, double rate)
{
    float pk = 0; for (auto v : m) pk = std::max (pk, std::abs (v));
    if (pk <= 0) return 0.0;
    double floorE = 0; const int fl = juce::jmin ((int) m.size(), juce::jmax (1, (int) (0.001 * rate)));
    for (int i = 0; i < fl; ++i) floorE += (double) m[(size_t) i] * m[(size_t) i];
    const float floorRms = (float) std::sqrt (floorE / fl);
    const float th = std::max (0.02f * pk, floorRms < 0.02f * pk ? 0.0f : 4.0f * floorRms);
    int i = 0; while (i < (int) m.size() && std::abs (m[(size_t) i]) < th) ++i;
    if (i >= (int) m.size()) return 0.0;
    if (i == 0) return 0.0;
    const float a0 = std::abs (m[(size_t) i - 1]), a1 = std::abs (m[(size_t) i]);
    return i - 1 + (a1 > a0 ? (th - a0) / (a1 - a0) : 1.0f);     // where it crosses, between two samples
}

// smooth band weights (sum to 1): raised-cosine crossovers, half an octave wide, in log frequency
inline std::array<float, kBands> bandWeights (float f, const std::array<float, 3>& x)
{
    std::array<float, kBands> w {}; float lowPart = 1.0f;
    for (int b = 0; b < 3; ++b)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (std::log2 (std::max (f, 1.0f) / x[(size_t) b]) + 0.25f) / 0.5f);
        const float up = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);   // 0 below, 1 above
        w[(size_t) b] = lowPart * (1.0f - up);
        lowPart *= up;
    }
    w[3] = lowPart;
    return w;
}

// log-spaced analysis bands for the phase match (1/6 octave)
struct LogBands
{
    std::vector<float> centre; std::vector<int> lo, hi;
    LogBands (int n, double rate)
    {
        for (double f = 30.0; f < std::min (18000.0, rate * 0.45); f *= std::pow (2.0, 1.0 / 6.0))
        {
            const int a = (int) std::floor (f * std::pow (2.0, -1.0 / 12.0) * n / rate), b = (int) std::ceil (f * std::pow (2.0, 1.0 / 12.0) * n / rate);
            centre.push_back ((float) f); lo.push_back (juce::jmax (1, a)); hi.push_back (juce::jmax (a + 1, b));
        }
    }
};

inline std::vector<float> displaySpectrum (const std::vector<cpx>& X, double rate)
{
    const int n = (int) X.size();
    std::vector<float> out ((size_t) kSpecPoints);
    for (int i = 0; i < kSpecPoints; ++i)
    {
        const double f0 = 20.0 * std::pow (1000.0, (double) i / kSpecPoints), f1 = 20.0 * std::pow (1000.0, (double) (i + 1) / kSpecPoints);
        int a = (int) (f0 * n / rate), b = juce::jmax (a + 1, (int) (f1 * n / rate));
        double e = 0; int c = 0;
        for (int k = a; k < b && k < n / 2; ++k) { e += std::norm (X[(size_t) k]); ++c; }
        out[(size_t) i] = (float) (10.0 * std::log10 (e / std::max (1, c) + 1e-20));
    }
    return out;
}

inline std::vector<float> displayWave (const float* d, int n, int start, int len)
{
    std::vector<float> w ((size_t) kWavePoints, 0.0f);
    for (int p = 0; p < kWavePoints; ++p)
    {
        const int a = start + (int) ((int64_t) p * len / kWavePoints), b = start + (int) ((int64_t) (p + 1) * len / kWavePoints);
        float v = 0;
        for (int i = juce::jmax (0, a); i < juce::jmin (n, juce::jmax (a + 1, b)); ++i) if (std::abs (d[i]) > std::abs (v)) v = d[i];
        w[(size_t) p] = v;
    }
    return w;
}

// ---- the render
// the pitch of a drum hit: the strongest partial from 40 Hz to 1 kHz in the 170 ms after its attack
// (Hann window, peak interpolated). 0 when nothing stands out clearly (noise, hats).
inline float detectPitch (const juce::AudioBuffer<float>& a, double rate, int from)
{
    const int N = 1 << (rate > 60000 ? 15 : 14), win = juce::jmin ((int) (0.17 * rate), N);
    from = juce::jmax (0, from);
    const int n = juce::jmin (win, a.getNumSamples() - from);
    if (n < (int) (0.03 * rate)) return 0.0f;
    std::vector<cpx> x ((size_t) N);
    for (int i = 0; i < n; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (n - 1));
        float m = 0; for (int c = 0; c < a.getNumChannels(); ++c) m += a.getSample (c, from + i);
        x[(size_t) i] = cpx (m * w, 0);
    }
    fft (x, false);
    const int lo = juce::jmax (2, (int) (40.0 * N / rate)), hi = juce::jmin (N / 2 - 2, (int) (1000.0 * N / rate));
    std::vector<float> mag ((size_t) (hi + 2));
    double mean = 0;
    for (int i = lo - 1; i <= hi + 1; ++i) mag[(size_t) i] = std::abs (x[(size_t) i]);
    int best = lo; for (int i = lo; i <= hi; ++i) { mean += mag[(size_t) i]; if (mag[(size_t) i] > mag[(size_t) best]) best = i; }
    mean /= (hi - lo + 1);
    if (mag[(size_t) best] < 6.0 * mean) return 0.0f;
    const float y0 = std::log (mag[(size_t) best - 1] + 1e-12f), y1 = std::log (mag[(size_t) best] + 1e-12f), y2 = std::log (mag[(size_t) best + 1] + 1e-12f);
    const float den = y0 - 2 * y1 + y2, frac = std::abs (den) > 1e-9f ? 0.5f * (y0 - y2) / den : 0.0f;
    return (float) ((best + juce::jlimit (-0.5f, 0.5f, frac)) * rate / N);
}

// a pitch as a note name and cents ("G3 +12c"), C3 = MIDI 60
inline juce::String noteName (float hz)
{
    if (hz <= 0) return "-";
    static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const double m = 69.0 + 12.0 * std::log2 (hz / 440.0);
    const int r = (int) std::lround (m), c = (int) std::lround ((m - r) * 100.0);
    return juce::String (nn[((r % 12) + 12) % 12]) + juce::String (r / 12 - 2) + (c == 0 ? juce::String() : " " + juce::String (c > 0 ? "+" : "") + juce::String (c) + "c");
}

// the master shaper's gain (dB) for a moment of the hit: d is fast against slow envelope in dB.
// ATTACK where the fast one leads (the front), SUSTAIN where it trails (the ring), PUMP in between (the body).
inline float masterShapeDb (float d, float atk, float pump, float sus)
{
    // (on a decaying hit d falls steadily: about 0 to -4 dB is the body, below that the ring takes over)
    const float wa = juce::jlimit (0.0f, 1.0f, d / 6.0f), ws = juce::jlimit (0.0f, 1.0f, (-d - 4.0f) / 6.0f);
    const float wp = juce::jlimit (0.0f, 1.0f, 1.0f - wa - ws);
    return atk * wa + pump * wp + sus * ws;
}

// the master shaper's detector: fast (0.5 ms up, 30 ms down) against slow (8 ms up, 300 ms down),
// the slower times scaled by SPEED; returns the gain in dB for the next sample (smoothed over 2 ms)
struct MasterDetector
{
    MasterDetector (double rate, float speed)
    {
        const double sc = std::pow (2.0, (50.0 - speed) / 25.0);   // 100: 4x faster, 0: 4x slower
        const auto k = [rate] (double sec) { return (float) std::exp (-1.0 / (sec * rate)); };
        fa = k (0.0005); fr = k (0.030 * sc); sa = k (0.008 * sc); sr = k (0.300 * sc); gs = k (0.002);
    }
    float next (float m, float atk, float pump, float sus)
    {
        ef = m > ef ? m + fa * (ef - m) : m + fr * (ef - m);
        es = m > es ? m + sa * (es - m) : m + sr * (es - m);
        d = 20.0f * std::log10 ((ef + 1e-9f) / (es + 1e-9f));
        const float gdb = masterShapeDb (d, atk, pump, sus);
        gsm = gdb + gs * (gsm - gdb);
        return gsm;
    }
    float fa, fr, sa, sr, gs, ef = 0, es = 0, gsm = 0, d = 0;
};

// the master shaper, stereo-linked, in place
inline void masterShape (juce::AudioBuffer<float>& a, double rate, float atk, float pump, float sus, float speed)
{
    if (std::abs (atk) < 0.05f && std::abs (pump) < 0.05f && std::abs (sus) < 0.05f) return;
    MasterDetector det (rate, speed);
    const int n = a.getNumSamples(), nc = a.getNumChannels();
    for (int i = 0; i < n; ++i)
    {
        float m = 0; for (int c = 0; c < nc; ++c) m = std::max (m, std::abs (a.getSample (c, i)));
        const float g = juce::Decibels::decibelsToGain (det.next (m, atk, pump, sus));
        for (int c = 0; c < nc; ++c) a.setSample (c, i, a.getSample (c, i) * g);
    }
}

// what the master shaper does to a plain drum hit (for the display): the hit's envelope before and after,
// and which part each point is in (0 attack, 1 pump, 2 sustain), over 400 ms
struct MasterPreview { std::vector<float> dry, wet; std::vector<int> part; };
inline MasterPreview masterPreview (float atk, float pump, float sus, float speed, int points = 240)
{
    const double rate = 4000.0; const int n = (int) (0.4 * rate), step = juce::jmax (1, n / points);
    MasterDetector det (rate, speed);
    MasterPreview p;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        const float e = (float) (std::min (1.0, t / 0.0015) * (0.25 * std::exp (-t / 0.012) + 0.75 * std::exp (-t / 0.11)));
        const float gdb = det.next (e, atk, pump, sus);
        if (i % step == 0)
        {
            p.dry.push_back (e); p.wet.push_back (e * juce::Decibels::decibelsToGain (gdb));
            const float d = det.d;
            p.part.push_back (d > 3.0f ? 0 : (d > -7.0f ? 1 : 2));
        }
    }
    return p;
}

// the clipper's curve, on a signal scaled so the ceiling is 1: straight up to the knee, then bent
// smoothly into the ceiling (soft 0: a hard clip at 1)
inline float clipCurve (float u, float soft)
{
    const float t = 1.0f - 0.8f * juce::jlimit (0.0f, 1.0f, soft), a = std::abs (u);
    if (a <= t) return u;
    const float y = t >= 0.999f ? 1.0f : t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
    return std::copysign (std::min (1.0f, y), u);
}

// the clipper, 4x oversampled (in the spectrum: the bent edges don't fold back down as aliasing)
inline void clipper (juce::AudioBuffer<float>& a, float ceilDb, float soft)
{
    const int n = a.getNumSamples(); if (n <= 0) return;
    int N = 1; while (N < n + 64) N <<= 1;
    const int U = 4, M = N * U;
    const float c = juce::Decibels::decibelsToGain (ceilDb);
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
    {
        std::vector<cpx> x ((size_t) N);
        for (int i = 0; i < n; ++i) x[(size_t) i] = a.getSample (ch, i) / c;
        fft (x, false);
        std::vector<cpx> up ((size_t) M);
        for (int i = 0; i < N / 2; ++i) { up[(size_t) i] = x[(size_t) i] * (float) U; if (i > 0) up[(size_t) (M - i)] = x[(size_t) (N - i)] * (float) U; }
        fft (up, true);
        for (auto& v : up) v = clipCurve (v.real(), soft);
        fft (up, false);
        for (int i = 0; i < N / 2; ++i) { x[(size_t) i] = up[(size_t) i] / (float) U; if (i > 0) x[(size_t) (N - i)] = up[(size_t) (M - i)] / (float) U; }
        x[(size_t) (N / 2)] = 0;
        fft (x, true);
        // the band-limited result can poke a hair over the ceiling between the 4x points: a final safety
        for (int i = 0; i < n; ++i) a.setSample (ch, i, c * juce::jlimit (-1.0f, 1.0f, x[(size_t) i].real()));
    }
}

inline Result render (const std::vector<const Layer*>& layers, const Settings& s, double rate)
{
    Result r; r.rate = rate; r.layers.resize (layers.size());
    std::vector<int> act;
    for (int k = 0; k < (int) layers.size(); ++k) if (layers[(size_t) k] != nullptr && ! layers[(size_t) k]->mute && layers[(size_t) k]->audio.getNumSamples() > 0) act.push_back (k);
    r.active = (int) act.size();
    if (act.empty()) { r.audio.setSize (2, 1); r.audio.clear(); return r; }
    const int lead = std::find (act.begin(), act.end(), s.lead) != act.end() ? s.lead : act.front();
    r.lead = lead;

    // 1. prepared layers, their attacks
    const double maxSec = 4.0;
    std::vector<juce::AudioBuffer<float>> buf (layers.size());
    std::vector<std::vector<float>> mono (layers.size());
    std::vector<double> onset (layers.size(), 0.0);
    for (int k : act)
    {
        buf[(size_t) k] = prepare (*layers[(size_t) k], rate, maxSec);
        buf[(size_t) k].applyGain (juce::Decibels::decibelsToGain (layers[(size_t) k]->gainDb));
        mono[(size_t) k] = monoOf (buf[(size_t) k]);
        onset[(size_t) k] = onsetOf (mono[(size_t) k], rate);
    }

    // 2. ALIGN: shift (samples, fractional) and polarity for each layer
    std::vector<double> shift (layers.size(), 0.0);
    std::vector<bool> flip (layers.size(), false);
    if (s.react)
    {
        // the low end of each, around the attack, for the correlation
        auto lowPassed = [] (const std::vector<float>& m, double fs)
        {
            std::vector<float> o (m.size()); const float a = (float) std::exp (-juce::MathConstants<double>::twoPi * 1500.0 / fs);
            float z1 = 0, z2 = 0;
            for (size_t i = 0; i < m.size(); ++i) { z1 = m[i] + a * (z1 - m[i]); z2 = z1 + a * (z2 - z1); o[i] = z2; }
            return o;
        };
        const auto L = lowPassed (mono[(size_t) lead], rate);
        // the attacks line up first (where each rises out of its silence, to a fraction of a sample). Then the first
        // 6 ms of the low end decide the polarity and nudge by at most 0.25 ms. (A longer or wider search would trade
        // a flip for half a period of the body, or follow two bodies that drift apart: the attack would smear.)
        const int win = (int) (0.006 * rate), pre = (int) (0.0005 * rate), maxLag = juce::jmax (1, (int) (0.00025 * rate));
        const double sigma = 0.00012 * rate;
        for (int k : act)
        {
            double sh = onset[(size_t) lead] - onset[(size_t) k];
            bool fl = false;
            if (k != lead)
            {
                const auto M = lowPassed (mono[(size_t) k], rate);
                double best = 0, bestScore = -1; int bestLag = 0; std::vector<double> cs ((size_t) (2 * maxLag + 1));
                const int ol = (int) std::lround (onset[(size_t) lead]), ok = (int) std::lround (onset[(size_t) k]);
                for (int lag = -maxLag; lag <= maxLag; ++lag)
                {
                    double c = 0;
                    for (int i = -pre; i < win; ++i)
                    {
                        const int a = ol + i, b = ok + i - lag;
                        if (a < 0 || b < 0 || a >= (int) L.size() || b >= (int) M.size()) continue;
                        c += (double) L[(size_t) a] * M[(size_t) b];
                    }
                    cs[(size_t) (lag + maxLag)] = c;
                    const double score = std::abs (c) * std::exp (-0.5 * (lag / sigma) * (lag / sigma));
                    if (score > bestScore) { bestScore = score; best = c; bestLag = lag; }
                }
                double frac = 0; const int ix = bestLag + maxLag;
                if (ix > 0 && ix < (int) cs.size() - 1)
                {
                    const double y0 = std::abs (cs[(size_t) ix - 1]), y1 = std::abs (cs[(size_t) ix]), y2 = std::abs (cs[(size_t) ix + 1]);
                    const double den = y0 - 2 * y1 + y2; if (std::abs (den) > 1e-12) frac = juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / den);
                }
                const double refine = juce::jlimit ((double) -maxLag, (double) maxLag, bestLag + frac);
                if (std::getenv ("MERGE_DEBUG") != nullptr)
                {
                    std::fprintf (stderr, "layer %d: onset %.2f (lead %.2f) lag %d frac %.2f c %.3g\n", k, onset[(size_t) k], onset[(size_t) lead], bestLag, frac, best);
                    for (int lag = -maxLag; lag <= maxLag; lag += 4) std::fprintf (stderr, "  %d:%.3g", lag, cs[(size_t) (lag + maxLag)]);
                    std::fprintf (stderr, "\n");
                }
                sh = (ol - ok) + refine;
                fl = best < 0;
            }
            if (layers[(size_t) k]->flipInvert) fl = ! fl;
            sh += layers[(size_t) k]->nudgeMs * 0.001 * rate;
            shift[(size_t) k] = sh; flip[(size_t) k] = fl;
        }
    }
    else
        for (int k : act) flip[(size_t) k] = layers[(size_t) k]->flipInvert;

    // 3. the timeline: every layer at its shift; the compound starts 2 ms before the lead's attack
    double earliest = 0, latest = 0;
    for (int k : act) { earliest = std::min (earliest, shift[(size_t) k]); latest = std::max (latest, shift[(size_t) k] + buf[(size_t) k].getNumSamples()); }
    const double origin = -earliest;                               // timeline index of a layer's sample 0 = origin + shift
    const int leadOnsetT = (int) std::lround (origin + shift[(size_t) lead] + onset[(size_t) lead]);
    const int start = s.react ? juce::jmax (0, leadOnsetT - (int) (0.002 * rate)) : 0;
    const int total = (int) std::ceil (latest - earliest);
    const int N = juce::jmin (1 << 19, nextPow2 (total + 4096));

    // 4. analysis window around the attack, for the phase match, the coherence and the spectra
    const int Nw = 8192, wPre = (int) (0.001 * rate), wLen = juce::jmin (Nw - wPre, (int) (0.080 * rate));
    auto window = [&] (const juce::AudioBuffer<float>& b, double placeShift, bool fl, std::vector<cpx>& X)
    {
        X.assign ((size_t) Nw, cpx());
        const double at0 = (s.react ? leadOnsetT : onset[(size_t) lead]) - wPre;
        for (int i = 0; i < wPre + wLen; ++i)
        {
            const double src = at0 + i - (origin + placeShift);           // fractional index in the layer
            const int i0 = (int) std::floor (src); const float fr = (float) (src - i0);
            auto at = [&] (int j) { return (j >= 0 && j < b.getNumSamples()) ? 0.5f * (b.getSample (0, j) + b.getSample (1, j)) : 0.0f; };
            float v = at (i0) + fr * (at (i0 + 1) - at (i0));
            const float t = (float) i / (wPre + wLen);
            const float w = t < 0.5f ? 1.0f : 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (t - 0.5f) * 2.0f);
            X[(size_t) i] = cpx ((fl ? -v : v) * w, 0.0f);
        }
        fft (X, false);
    };
    // with REACT off the raw stack is analysed at the lead's raw attack
    std::vector<std::vector<cpx>> Xw (layers.size());
    for (int k : act) window (buf[(size_t) k], s.react ? shift[(size_t) k] : 0.0, flip[(size_t) k], Xw[(size_t) k]);

    // CATALYST: the rotation for each layer, at the log bands
    const LogBands lb (Nw, rate);
    const int nb = (int) lb.centre.size();
    std::vector<std::vector<cpx>> rot (layers.size(), std::vector<cpx> ((size_t) nb, cpx (1, 0)));
    if (s.react && s.catalyst > 0.001f)
        for (int k : act)
        {
            if (k == lead) continue;
            for (int b = 0; b < nb; ++b)
            {
                cpx P; double El = 0, Ek = 0;
                for (int i = lb.lo[(size_t) b]; i < lb.hi[(size_t) b]; ++i)
                {
                    P += Xw[(size_t) lead][(size_t) i] * std::conj (Xw[(size_t) k][(size_t) i]);
                    El += std::norm (Xw[(size_t) lead][(size_t) i]); Ek += std::norm (Xw[(size_t) k][(size_t) i]);
                }
                if (El < 1e-12 || Ek < 1e-12 || std::abs (P) < 1e-15) continue;
                const float overlap = (float) (2.0 * std::sqrt (El * Ek) / (El + Ek));            // 1 where both are equally present
                const float theta = std::arg (P) * s.catalyst * overlap;
                rot[(size_t) k][(size_t) b] = std::polar (1.0f, theta);
            }
        }
    auto rotationAt = [&] (int k, float f) -> cpx
    {
        if (! s.react || k == lead || f <= lb.centre.front()) return rot[(size_t) k].front();
        if (f >= lb.centre.back()) return rot[(size_t) k].back();
        const float pos = (float) (std::log2 (f / lb.centre.front()) * 6.0);
        const int i = juce::jlimit (0, nb - 2, (int) pos); const float t = pos - i;
        const cpx v = rot[(size_t) k][(size_t) i] * (1.0f - t) + rot[(size_t) k][(size_t) i + 1] * t;
        return std::abs (v) > 1e-6f ? v / std::abs (v) : cpx (1, 0);
    };
    // FOCUS: how much of each layer stays in each band
    juce::uint32 activeMask = 0; for (int k : act) activeMask |= 1u << k;
    auto focusAt = [&] (int k, float f) -> float
    {
        if (! s.react) return 1.0f;
        const auto w = bandWeights (f, s.xover); float g = 0;
        for (int b = 0; b < kBands; ++b)
        {
            const juce::uint32 m = s.owner[(size_t) b] & activeMask;     // owners that aren't playing don't count
            g += w[(size_t) b] * ((m == 0 || ((m >> k) & 1u) != 0) ? 1.0f : 1.0f - s.focus);
        }
        return g;
    };

    // coherence, raw and reacted, per band: |sum|^2 against (sum of |X|)^2 over the window
    auto coherence = [&] (bool reacted, std::array<float, kBands>& perBand) -> float
    {
        std::vector<std::vector<cpx>> Xr;
        if (! reacted)   // the raw stack: every layer from its start, no flip, the lead's raw attack
        {
            Xr.resize (layers.size());
            for (int k : act)
            {
                std::vector<cpx> X; X.assign ((size_t) Nw, cpx());
                const int at0 = (int) std::lround (onset[(size_t) lead]) - wPre;
                for (int i = 0; i < wPre + wLen; ++i)
                {
                    const int j = at0 + i; const auto& b = buf[(size_t) k];
                    float v = (j >= 0 && j < b.getNumSamples()) ? 0.5f * (b.getSample (0, j) + b.getSample (1, j)) : 0.0f;
                    if (layers[(size_t) k]->flipInvert) v = -v;
                    const float t = (float) i / (wPre + wLen);
                    X[(size_t) i] = cpx (v * (t < 0.5f ? 1.0f : 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (t - 0.5f) * 2.0f)), 0);
                }
                fft (X, false); Xr[(size_t) k] = std::move (X);
            }
        }
        std::array<double, kBands> num {}, den {};
        for (int i = 1; i < Nw / 2; ++i)
        {
            const float f = (float) (i * rate / Nw);
            if (f < 20.0f || f > 20000.0f) continue;
            cpx sum; double mag = 0;
            for (int k : act)
            {
                cpx x = reacted ? Xw[(size_t) k][(size_t) i] * rotationAt (k, f) * focusAt (k, f) : Xr[(size_t) k][(size_t) i];
                sum += x; mag += std::abs (x);
            }
            const auto w = bandWeights (f, s.xover);
            for (int b = 0; b < kBands; ++b) { num[(size_t) b] += w[(size_t) b] * std::norm (sum); den[(size_t) b] += w[(size_t) b] * mag * mag; }
        }
        double tn = 0, td = 0;
        for (int b = 0; b < kBands; ++b) { perBand[(size_t) b] = den[(size_t) b] > 1e-15 ? (float) (num[(size_t) b] / den[(size_t) b]) : 1.0f; tn += num[(size_t) b]; td += den[(size_t) b]; }
        return td > 1e-15 ? (float) (tn / td) : 1.0f;
    };
    r.cohRaw = coherence (false, r.bandRaw);
    if (s.react) r.cohReact = coherence (true, r.bandReact); else { r.cohReact = r.cohRaw; r.bandReact = r.bandRaw; }

    // 5. the compound: each layer placed (fractional shift in the spectrum), flipped, rotated, focused, summed
    std::array<std::vector<cpx>, 2> sum { std::vector<cpx> ((size_t) N), std::vector<cpx> ((size_t) N) };
    std::vector<cpx> X ((size_t) N);
    for (int k : act)
    {
        const auto& b = buf[(size_t) k];
        const double place = origin + shift[(size_t) k];
        const int ip = (int) std::floor (place); const double fp = place - ip;
        for (int c = 0; c < 2; ++c)
        {
            std::fill (X.begin(), X.end(), cpx());
            const float sg = flip[(size_t) k] ? -1.0f : 1.0f;
            for (int i = 0; i < b.getNumSamples() && ip + i < N; ++i) if (ip + i >= 0) X[(size_t) (ip + i)] = cpx (sg * b.getSample (c, i), 0);
            fft (X, false);
            for (int i = 0; i <= N / 2; ++i)
            {
                const float f = (float) (i * rate / N);
                cpx g = std::polar (1.0f, (float) (-juce::MathConstants<double>::twoPi * i * fp / N)) * rotationAt (k, f) * focusAt (k, f);
                sum[(size_t) c][(size_t) i] += X[(size_t) i] * g;
                if (i > 0 && i < N / 2) sum[(size_t) c][(size_t) (N - i)] += X[(size_t) (N - i)] * std::conj (g);
            }
        }
    }

    // SHAPE: per band attack / sustain on the compound
    auto anyOn = [] (const std::array<float, kBands>& v) { return std::any_of (v.begin(), v.end(), [] (float x) { return std::abs (x) > 0.05f; }); };
    const bool shaping = s.react && (anyOn (s.attack) || anyOn (s.sustain));
    int len = juce::jmax (1, juce::jmin (total - start, (int) (s.tailMs * 0.001 * rate)));
    r.audio.setSize (2, len); r.audio.clear();
    for (int c = 0; c < 2; ++c)
    {
        if (! shaping)
        {
            auto t = sum[(size_t) c]; fft (t, true);
            for (int i = 0; i < len; ++i) r.audio.setSample (c, i, t[(size_t) (start + i)].real());
            continue;
        }
        std::vector<float> outC ((size_t) len, 0.0f);
        for (int b = 0; b < kBands; ++b)
        {
            auto t = sum[(size_t) c];
            for (int i = 0; i <= N / 2; ++i)
            {
                const float w = bandWeights ((float) (i * rate / N), s.xover)[(size_t) b];
                t[(size_t) i] *= w; if (i > 0 && i < N / 2) t[(size_t) (N - i)] *= w;
            }
            fft (t, true);
                        // fast (0.5 ms up, 30 ms down) against slow (20 ms up, 300 ms down): fast above slow is the hit's front,
            // fast below slow is what rings after it
            const auto k = [rate] (double sec) { return (float) std::exp (-1.0 / (sec * rate)); };
            const float fa = k (0.0005), fr = k (0.030), sa = k (0.020), sr = k (0.300), gs = k (0.002);
            float ef = 0, es = 0, gsm = 0;
            for (int i = 0; i < len; ++i)
            {
                const float v = t[(size_t) (start + i)].real(), a = std::abs (v);
                ef = a > ef ? a + fa * (ef - a) : a + fr * (ef - a);
                es = a > es ? a + sa * (es - a) : a + sr * (es - a);
                const float d = 20.0f * std::log10 ((ef + 1e-9f) / (es + 1e-9f));
                const float gdb = s.attack[(size_t) b] * juce::jlimit (0.0f, 1.0f, d / 6.0f) + s.sustain[(size_t) b] * juce::jlimit (0.0f, 1.0f, -d / 6.0f);
                gsm = gdb + gs * (gsm - gdb);
                outC[(size_t) i] += v * juce::Decibels::decibelsToGain (gsm);
            }
        }
        for (int i = 0; i < len; ++i) r.audio.setSample (c, i, outC[(size_t) i]);
    }
    // MASTER SHAPER: attack / pump / sustain on the whole sound (before the tail's fade)
    masterShape (r.audio, rate, s.mAttack, s.mPump, s.mSustain, s.mSpeed);
    // TAIL: a fade over the last 40 % of the chosen length (only when the length cuts the sound short)
    if (len < total - start)
    {
        const int f0 = (int) (len * 0.6);
        for (int c = 0; c < 2; ++c) for (int i = f0; i < len; ++i)
        {
            const float t = (float) (i - f0) / (len - f0);
            r.audio.setSample (c, i, r.audio.getSample (c, i) * (0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * t)));
        }
    }
    {   // a short fade-in so the very first sample can't click
        const int fi = juce::jmin (len, (int) (0.0005 * rate));
        for (int c = 0; c < 2; ++c) for (int i = 0; i < fi; ++i) r.audio.setSample (c, i, r.audio.getSample (c, i) * (float) i / fi);
    }
    // the compound as made, for the pictures (they line up with the layers)
    const juce::AudioBuffer<float> pre (r.audio);
    const int preLen = len;
    // KEY: its pitch, then (if a key is set) resampled to the nearest octave of that note, at most 6 semitones away
    r.pitchHz = detectPitch (r.audio, rate, (int) ((leadOnsetT - start) + 0.004 * rate));
    if (s.key >= 0 && r.pitchHz > 0)
    {
        const double note = 69.0 + 12.0 * std::log2 (r.pitchHz / 440.0);
        double d = s.key - std::fmod (note, 12.0);
        while (d >= 6.0) d -= 12.0; while (d < -6.0) d += 12.0;
        r.tunedSemis = (float) d;
        if (std::abs (d) > 0.005)
        {
            Layer t; t.audio = r.audio; t.rate = rate; t.tune = (float) d;
            r.audio = prepare (t, rate, 30.0);
            len = r.audio.getNumSamples();
        }
    }
    r.audio.applyGain (juce::Decibels::decibelsToGain (s.outDb));
    // CLIP: after OUTPUT, so OUTPUT drives into it
    if (s.clip)
    {
        r.shavedDb = juce::jmax (0.0f, juce::Decibels::gainToDecibels (r.audio.getMagnitude (0, len), -100.0f) - s.clipDb);
        clipper (r.audio, s.clipDb, s.clipSoft);
    }
    r.peakDb = juce::Decibels::gainToDecibels (r.audio.getMagnitude (0, len), -100.0f);
    r.lengthMs = (float) (len * 1000.0 / rate);
    {
        const int a = juce::jlimit (0, len - 1, (int) ((leadOnsetT - start) * std::pow (2.0, -r.tunedSemis / 12.0)));
        const int n = juce::jmax (1, juce::jmin (len - a, (int) (0.1 * rate)));
        double e = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) e += (double) r.audio.getSample (c, a + i) * r.audio.getSample (c, a + i);
        r.rmsDb = (float) (10.0 * std::log10 (e / (2.0 * n) + 1e-20));
        r.crestDb = r.peakDb - r.rmsDb;
    }

    // display: the view window (the attack and up to 300 ms after), each layer and the compound
    const int viewStart = start, viewLen = juce::jmax (16, juce::jmin (preLen, (int) (0.300 * rate)));
    r.viewMs = (float) (viewLen * 1000.0 / rate);
    r.onsetMs = (float) ((leadOnsetT - start) * 1000.0 / rate);
    if (! s.react) r.onsetMs = (float) (onset[(size_t) lead] * 1000.0 / rate);
    for (int k : act)
    {
        auto& li = r.layers[(size_t) k];
        li.active = true; li.flipped = flip[(size_t) k];
        li.offsetMs = (float) (shift[(size_t) k] * 1000.0 / rate);
        // the layer as placed (time domain, linear interpolation for the fraction), for the view
        std::vector<float> placed ((size_t) viewLen, 0.0f);
        const auto& m = mono[(size_t) k];
        for (int i = 0; i < viewLen; ++i)
        {
            const double src = viewStart + i - (origin + shift[(size_t) k]);
            const int i0 = (int) std::floor (src); const float fr = (float) (src - i0);
            auto at = [&] (int j) { return (j >= 0 && j < (int) m.size()) ? m[(size_t) j] : 0.0f; };
            placed[(size_t) i] = (flip[(size_t) k] ? -1.0f : 1.0f) * (at (i0) + fr * (at (i0 + 1) - at (i0)));
        }
        li.wave = displayWave (placed.data(), viewLen, 0, viewLen);
        std::vector<cpx> Xs (Xw[(size_t) k]);
        for (int i = 0; i < Nw; ++i) { const float f = (float) (std::min (i, Nw - i) * rate / Nw); Xs[(size_t) i] *= rotationAt (k, f) * focusAt (k, f); }
        li.spectrum = displaySpectrum (Xs, rate);
    }
    {
        std::vector<float> cm ((size_t) preLen);
        const float og = juce::Decibels::decibelsToGain (s.outDb);
        for (int i = 0; i < preLen; ++i) cm[(size_t) i] = 0.5f * og * (pre.getSample (0, i) + pre.getSample (1, i));
        r.wave = displayWave (cm.data(), preLen, 0, viewLen);
        std::vector<cpx> Xc ((size_t) Nw);
        const int c0 = juce::jmax (0, (int) (r.onsetMs * 0.001 * rate) - wPre);
        for (int i = 0; i < wPre + wLen && c0 + i < preLen; ++i)
        {
            const float t = (float) i / (wPre + wLen);
            Xc[(size_t) i] = cpx (cm[(size_t) (c0 + i)] * (t < 0.5f ? 1.0f : 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (t - 0.5f) * 2.0f)), 0);
        }
        fft (Xc, false);
        r.spectrum = displaySpectrum (Xc, rate);
    }
    return r;
}
}
