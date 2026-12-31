#pragma once
// BACKDRAFT's engine: a short sample in, a transition out, made ahead of time (nothing here runs on the audio thread).
//
// Everything is built in "tail time": sample 0 is the drop, and later samples lie further before it. In tail time a
// riser is simply the sample's reverb tail with its hit taken off; turned round, it climbs and stops at the drop.
//   the space   the sample convolved with noise that dies away by exactly RISE dB over the length, so the climb is a
//               straight line in dB whatever the length, and no ring of its own colours a held note
//   the echoes  put on the song's grid counting back from the drop, read forwards or backwards, twice or four times
//               as close together towards it
//   the lanes   volume, filter, pitch, width and grit over the riser's length
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace bd
{
constexpr double kPi = 3.14159265358979323846;
enum LaneId { Volume, Filter, Pitch, Width, Grit, kLanes };
enum Type { Riser, Downlifter, Drone };
enum Drop { Nothing, TheSample, Impact, Both };
enum Noise { NoNoise, White, Pink };
enum FxId { Phaser, Chorus, Flanger, kFx };

using Stereo = std::array<std::vector<float>, 2>;

struct Dot { float x = 0.5f, v = 0.5f, bend = 0; };                // a point on the line: where, how high, and how the stretch after it bends
constexpr int kMaxDots = 12;
struct Lane { float from = 0, to = 1, bend = 0; std::array<Dot, kMaxDots> dot {}; int dots = 0; };   // 0..1 at the start and at the drop; bend -1..1 (of the first stretch); dots in order
inline double bent (double x, double bend)                          // 0..1 to 0..1. Up: late and steep; down: early
{
    x = std::clamp (x, 0.0, 1.0); const double k = std::pow (2.0, 3.0 * std::abs (bend));
    return bend >= 0 ? std::pow (x, k) : 1.0 - std::pow (1.0 - x, k);
}
inline float laneAt (const Lane& l, double x, double end = 1)      // (the lines after the drop count in beats, up to the end of the sound)
{
    x = std::clamp (x, 0.0, end); double x0 = 0, x1 = end; float a = l.from, b = l.to, c = l.bend;
    for (int i = 0; i < l.dots; ++i) { const auto& d = l.dot[(size_t) i]; if (x < d.x) { x1 = d.x; b = d.v; break; } x0 = d.x; a = d.v; c = d.bend; }
    return (float) (a + (b - a) * bent (x1 - x0 > 1e-9 ? (x - x0) / (x1 - x0) : 1.0, c));
}
inline double volumeDb (float v) { return -48.0 + 48.0 * v; }       // (0: silent)
inline double filterHz (float v) { return 20.0 * std::pow (1000.0, (double) v); }
inline double pitchSt (float v) { return -24.0 + 48.0 * v; }
inline double widthOf (float v) { return 2.0 * v; }

struct Fx { bool on = false; double cycle = 4; float depth = 0.6f, feed = 0.3f, mix = 0.5f, build = 0; };   // cycle: beats for one sweep; build: 0 even, 1 grows from nothing to the drop

struct Params
{
    int type = Riser; double bars = 2, bpm = 128;
    float trimA = 0, trimB = 1, tune = 0;                          // the part of the sample used; semitones
    float rise = 36, tone = 0.6f, grain = 0, shimmer = 0.2f, hit = 0;
    bool echo = true; double echoBeats = 0.5; int speed = 1; float echoDb = -8; bool forward = true;   // speed: 0, 1 (x2), 2 (x4)
    std::array<Lane, kLanes> lane { { { 1, 1, 0 }, { 0.5f, 1, 0.2f }, { 0.5f, 0.5f, 0 }, { 0.2f, 0.6f, 0 }, { 0, 0, 0 } } };
    std::array<Lane, kLanes> after { { { 1, 1, 0 }, { 1, 1, 0 }, { 0.5f, 0.5f, 0 }, { 0.5f, 0.5f, 0 }, { 0, 0, 0 } } };   // the same lines for what plays after the drop; their dots in beats
    float wash = 1;                                                 // how much of the space there is (1: all; 0: only the echoes, the hit and the noise, dry)
    int drop = Nothing; float dropDb = 0, lowCut = 120, outDb = 0; std::uint32_t seed = 1;
    float hitDb = 0, hitHz = 45, punch = 0.5f, hitSecs = 1.6f, noise = 0;                          // the impact: its level, note, pitch drop and click, length, noise
    float verb = 0.4f, verbSecs = 2.2f;                             // reverb on what hits at the drop: how much, how long (to -60 dB)
    float delay = 0.35f, delayBeats = 0.75f, delayFeed = 0.35f;     // and echoes of it, on the song's grid; they ring in the reverb too
    int noiseType = NoNoise; float noiseDb = -12;                    // a layer of noise under the riser: it climbs with RISE and goes through the lanes and the effects
    std::array<Fx, kFx> fx;
};

struct Result { Stereo audio; double rate = 48000; long dropAt = 0, length = 0, tail = 0; std::vector<double> echoAt; };   // dropAt: where the drop is; tail: how long the lines after it are; echoAt: 0..1

// ---------------------------------------------------------------- pieces
struct Rng { std::uint64_t s; explicit Rng (std::uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { for (int i = 0; i < 8; ++i) next(); }
             std::uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
             double uni() { return (double) (next() >> 11) / 9007199254740992.0; }
             double bi() { return 2 * uni() - 1; }
             double gauss() { return (uni() + uni() + uni() + uni() - 2.0) * 1.7320508; } };

class Fft                                                          // power of two, in place
{
public:
    explicit Fft (int order) : n (1 << order), w ((size_t) n / 2), rev ((size_t) n)
    {   for (int i = 0; i < n / 2; ++i) w[(size_t) i] = std::polar (1.0f, (float) (-2 * kPi * i / n));
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b); rev[(size_t) i] = r; } }
    void run (std::complex<float>* x, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (rev[(size_t) i] > i) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {   const int half = len / 2, step = n / len;
            for (int a = 0; a < n; a += len)
                for (int j = 0; j < half; ++j)
                {   const auto t = w[(size_t) (j * step)]; const float ti = inverse ? -t.imag() : t.imag();
                    const float br = x[a + j + half].real(), bi = x[a + j + half].imag(), vr = br * t.real() - bi * ti, vi = br * ti + bi * t.real();
                    const auto u = x[a + j]; x[a + j] = { u.real() + vr, u.imag() + vi }; x[a + j + half] = { u.real() - vr, u.imag() - vi }; } }
        if (inverse) for (int i = 0; i < n; ++i) x[i] /= (float) n;
    }
    const int n;
private:
    std::vector<std::complex<float>> w; std::vector<int> rev;
};

// one sound through a stereo response, the first `want` samples of it
inline Stereo convolve (const std::vector<float>& x, const Stereo& ir, long want)
{
    const long M = (long) x.size(), N = (long) ir[0].size(); int order = 16; while ((1L << order) < 4 * M) ++order;
    const Fft fft (order); const long F = fft.n, step = F - M + 1;
    Stereo out; for (auto& o : out) o.assign ((size_t) want, 0.0f);
    std::vector<std::complex<float>> X ((size_t) F), Y ((size_t) F);
    for (long i = 0; i < M; ++i) X[(size_t) i] = x[(size_t) i];
    fft.run (X.data(), false);
    for (long a = 0; a < N && a < want; a += step)
    {   std::fill (Y.begin(), Y.end(), std::complex<float> {});
        for (long i = 0; i < step && a + i < N; ++i) Y[(size_t) i] = { ir[0][(size_t) (a + i)], ir[1][(size_t) (a + i)] };   // left and right side by side
        fft.run (Y.data(), false);
        for (long i = 0; i < F; ++i) Y[(size_t) i] = { Y[(size_t) i].real() * X[(size_t) i].real() - Y[(size_t) i].imag() * X[(size_t) i].imag(), Y[(size_t) i].real() * X[(size_t) i].imag() + Y[(size_t) i].imag() * X[(size_t) i].real() };
        fft.run (Y.data(), true);
        for (long i = 0; i < F && a + i < want; ++i) { out[0][(size_t) (a + i)] += Y[(size_t) i].real(); out[1][(size_t) (a + i)] += Y[(size_t) i].imag(); } }
    return out;
}

// x at position p, low-passed when it is read faster than it was made (rate > 1), so nothing folds back
inline float readSinc (const std::vector<float>& x, double p, double rate)
{
    const double cut = rate > 1.0 ? 1.0 / rate : 1.0; const int half = (int) std::ceil (8.0 / cut);
    const long c = (long) std::floor (p); double y = 0;
    for (long i = c - half + 1; i <= c + half; ++i)
    {   if (i < 0 || i >= (long) x.size()) continue;
        const double d = p - (double) i, w = 0.5 + 0.5 * std::cos (kPi * d / half), a = kPi * d * cut;
        y += x[(size_t) i] * w * cut * (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a); }
    return (float) y;
}
inline Stereo resampled (const Stereo& x, double rate)              // rate 2: an octave up, half as long
{
    const long n = std::max (1L, (long) std::floor ((double) x[0].size() / rate)); Stereo y; for (int c = 0; c < 2; ++c) { y[(size_t) c].resize ((size_t) n); for (long i = 0; i < n; ++i) y[(size_t) c][(size_t) i] = readSinc (x[(size_t) c], (double) i * rate, rate); }
    return y;
}
inline std::vector<float> monoOf (const Stereo& s) { std::vector<float> m (s[0].size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (s[0][i] + s[1][i]); return m; }
inline double peakOf (const Stereo& s, long from = 0, long to = -1) { double p = 0; for (auto& c : s) for (long i = from; i < (to < 0 ? (long) c.size() : std::min (to, (long) c.size())); ++i) p = std::max (p, (double) std::abs (c[(size_t) i])); return p; }

// The space: noise dying away by `fall` dB over `n` samples, the highs faster the darker the TONE. GRAIN thins the noise
// out until single copies of the sample can be told apart, each at its own place left to right.
inline Stereo space (long n, double sr, double fall, float tone, float grain, std::uint64_t seed)
{
    Rng r (seed); Stereo ir; for (auto& c : ir) c.assign ((size_t) n, 0.0f);
    if (grain < 0.01f) { for (long i = 0; i < n; ++i) for (auto& c : ir) c[(size_t) i] = (float) r.gauss(); }
    else
    {   const double perSec = sr * std::pow (10.0 / sr, (double) grain), gap = sr / perSec, amp = std::sqrt (gap);
        for (double t = gap * r.uni(); t < (double) n; t += gap * (0.25 + 1.5 * r.uni()))
        {   const double pan = kPi / 4 * (1 + 0.95 * r.bi()), a = amp * 1.414 * (r.uni() < 0.5 ? -1 : 1);
            ir[0][(size_t) t] += (float) (a * std::cos (pan)); ir[1][(size_t) t] += (float) (a * std::sin (pan)); } }
    // three bands, each with its own fall
    const double dark = 1.0 - tone, aL = 1 - std::exp (-2 * kPi * 500 / sr), aH = 1 - std::exp (-2 * kPi * 3500 / sr);
    const double k0 = -fall / n * std::log (10.0) / 20.0, kM = k0 * (1 + 0.35 * dark), kH = k0 * (1 + 1.6 * dark), hiLevel = std::pow (10.0, -10.0 * dark / 20);
    const long on = (long) (0.012 * sr);
    for (auto& c : ir)
    {   double lo = 0, lm = 0, eL = 1, eM = 1, eH = hiLevel; const double dL = std::exp (k0), dM = std::exp (kM), dH = std::exp (kH);
        for (long i = 0; i < n; ++i)
        {   const double x = c[(size_t) i]; lo += aL * (x - lo); lm += aH * (x - lm);
            const double y = lo * eL + (lm - lo) * eM + (x - lm) * eH; eL *= dL; eM *= dM; eH *= dH;
            c[(size_t) i] = (float) (y * (i < on ? (double) i / on : 1.0)); } }
    return ir;
}

struct Svf                                                         // a 12 dB low or high pass (Simper's), clean while its cutoff moves
{
    double a1 = 0, a2 = 0, a3 = 0, k = 1.414, s1 = 0, s2 = 0;
    void set (double hz, double sr, double q) { const double g = std::tan (kPi * std::min (hz, 0.49 * sr) / sr); k = 1 / q; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    double low (double x) { const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return v2; }
    double high (double x) { const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return x - k * v1 - v2; }
};
inline double lnCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2 * a)) - 0.6931471805599453; }

// how long before the drop each echo is (beats): every `beats`, twice (and four times) as close in the last quarter(s)
inline std::vector<double> echoGrid (double total, double beats, int speed)
{
    std::vector<double> t; double at = 0;
    for (int guard = 0; guard < 2000; ++guard)
    {   const double q = at / total; const int s = q < 0.25 - 1e-9 ? speed : q < 0.5 - 1e-9 ? std::max (0, speed - 1) : 0;
        at += beats / (1 << s); if (at >= total - 1e-6) break; t.push_back (at); }
    return t;
}

// ---------------------------------------------------------------- phaser, chorus, flanger
// Their sweeps are counted from the drop in beats, so they always meet it at the same point. `up`: the time runs towards
// the drop (a riser) or away from it (a downlifter).
struct DelayLine { std::vector<float> b; int w = 0, mask = 0; void size (int n) { int s = 1; while (s < n) s <<= 1; b.assign ((size_t) s, 0.0f); mask = s - 1; }
                   void push (double v) { b[(size_t) (w++ & mask)] = (float) v; }
                   double read (double d) const { const double p = (double) w - 1 - d; const int i = (int) std::floor (p); const double f = p - i; auto at = [&] (int k) { return (double) b[(size_t) ((i + k) & mask)]; };
                       const double a = at (-1), c = at (0), e = at (1), g = at (2); return c + 0.5 * f * (e - a + f * (2 * a - 5 * c + 4 * e - g + f * (3 * (c - e) + g - a))); } };
inline void effect (Stereo& y, int which, const Fx& fx, double sr, double beatSamples, bool up)
{
    if (! fx.on || fx.mix < 0.002f) return; const long L = (long) y[0].size(); const double cyc = std::max (0.05, fx.cycle) * beatSamples, hz = sr / cyc;
    std::array<DelayLine, 2> dl; for (auto& d : dl) d.size ((int) (0.06 * sr) + 8);
    std::array<std::array<double, 8>, 2> z {}; double last[2] {}, k[2] {}; const double fb = which == Phaser ? 0.85 * fx.feed : which == Flanger ? 0.9 * fx.feed : 0.45 * fx.feed;
    for (long i = 0; i < L; ++i)
    {   const double away = up ? (double) (L - i) : (double) i, ph = away / cyc, x = up ? (double) i / L : 1 - (double) i / L; const double m = fx.mix * (1 - fx.build + fx.build * x * x); double in[2] { y[0][(size_t) i], y[1][(size_t) i] }, wet[2];
        for (int c = 0; c < 2; ++c)
        {   const double lfo = std::cos (2 * kPi * (ph + (c ? 0.2 : 0.0)));
            if (which == Phaser)
            {   if ((i & 7) == 0) { const double f = 900 * std::pow (2.0, 2.3 * fx.depth * lfo), g = std::tan (kPi * std::min (f, 0.45 * sr) / sr); k[c] = (g - 1) / (g + 1); }
                double v = in[c] + fb * last[c]; for (int s = 0; s < 6; ++s) { const double o = k[c] * v + z[(size_t) c][(size_t) s]; z[(size_t) c][(size_t) s] = v - k[c] * o; v = o; } last[c] = v; wet[c] = 0.5 * (in[c] + v); }
            else if (which == Flanger)
            {   const double ms = 0.35 * std::pow (24.0, 0.5 + 0.5 * fx.depth * lfo); dl[(size_t) c].push (in[c] + std::tanh (fb * last[c])); last[c] = dl[(size_t) c].read (1 + ms * 0.001 * sr); wet[c] = 0.6 * (in[c] + last[c]); }
            else wet[c] = 0; }
        if (which == Chorus)
        {   const double sweep = 0.001 * sr * fx.depth * std::min (6.0, 2.2 / std::max (0.05, hz)); double v[3];       // (faster sweeps go less far: a chorus, not a siren)
            for (int c = 0; c < 2; ++c) dl[(size_t) c].push (in[c] + std::tanh (fb * last[c]));
            for (int n = 0; n < 3; ++n) { const double d = 0.001 * sr * (12 + 4.5 * n) + sweep * (1 + std::cos (2 * kPi * (ph + n / 3.0))); v[n] = 0.5 * (dl[0].read (d) + dl[1].read (d)); if (n == 1) v[n] *= 0.8; }
            last[0] = v[0]; last[1] = v[2]; wet[0] = 0.75 * in[0] + 0.75 * v[0] + 0.4 * v[1] - 0.2 * v[2]; wet[1] = 0.75 * in[1] + 0.75 * v[2] + 0.4 * v[1] - 0.2 * v[0]; }
        for (int c = 0; c < 2; ++c) y[(size_t) c][(size_t) i] = (float) (in[c] + m * (wet[c] - in[c])); }
}

// ---------------------------------------------------------------- the lines: volume, filter, width, grit
inline bool plain (const Lane& l, float v) { if (l.from != v || l.to != v) return false; for (int i = 0; i < l.dots; ++i) if (l.dot[(size_t) i].v != v) return false; return true; }
template <typename At> void shape (Stereo& y, double sr, float lowCut, At&& at)   // at (lane, sample): 0..1
{
    std::array<Svf, 2> f1, f2, h1, h2; for (auto* f : { &h1, &h2 }) for (auto& s : *f) s.set (std::max (10.0f, lowCut), sr, f == &h1 ? 0.541 : 1.307);
    double vol = 0, wid = 1, drv = 0, x1[2] {}; bool open = false; const long L = (long) y[0].size();
    for (long i = 0; i < L; ++i)
    {   if ((i & 15) == 0)
        {   const float v = at (Volume, i); vol = v <= 0.002f ? 0.0 : std::pow (10.0, volumeDb (v) / 20);
            const double hz = filterHz (at (Filter, i)); open = hz > 19500; for (int c = 0; c < 2; ++c) { f1[(size_t) c].set (hz, sr, 0.541); f2[(size_t) c].set (hz, sr, 1.5); }
            wid = widthOf (at (Width, i)); drv = 0.5 * at (Grit, i); }   // (half of what the curve could do: more was only fuzz)
        double v[2];
        for (int c = 0; c < 2; ++c)
        {   double s = y[(size_t) c][(size_t) i]; if (lowCut > 21) s = h2[(size_t) c].high (h1[(size_t) c].high (s));
            const double fl = f2[(size_t) c].low (f1[(size_t) c].low (s)); if (! open) s = fl;
            const double d = s * (1 + 15 * drv * drv + 3 * drv), dx = d - x1[c];       // GRIT: tanh, its aliasing averaged away
            const double sh = std::abs (dx) < 1e-5 ? std::tanh (0.5 * (d + x1[c])) : (lnCosh (d) - lnCosh (x1[c])) / dx; x1[c] = d;
            if (drv > 0.002) { const double mix = std::min (1.0, drv * 8); s += mix * (sh * (1 - 0.35 * drv) - s); }
            v[c] = s; }
        const double m = 0.5 * (v[0] + v[1]), sd = 0.5 * (v[0] - v[1]) * wid; y[0][(size_t) i] = (float) (vol * (m + sd)); y[1][(size_t) i] = (float) (vol * (m - sd)); }
}

// ---------------------------------------------------------------- the whole thing
inline Result render (const Stereo& source, double sourceRate, const Params& p, double sr)
{
    Result res; res.rate = sr;
    const long total = (long) source[0].size(); if (total < 32) return res;
    const double beats = p.bars * 4, L0 = beats * 60.0 / std::clamp (p.bpm, 30.0, 400.0) * sr; const long L = std::max (64L, (long) std::llround (L0));
    // the sample: its part, at this rate, tuned
    Stereo chop; {
        long a = (long) (std::clamp (p.trimA, 0.0f, 1.0f) * total), b = (long) (std::clamp (p.trimB, 0.0f, 1.0f) * total); if (b - a < 64) { a = std::clamp (a, 0L, std::max (0L, total - 64)); b = std::min (total, a + 64); }
        Stereo cut; for (int c = 0; c < 2; ++c) cut[(size_t) c].assign (source[(size_t) c].begin() + a, source[(size_t) c].begin() + b);
        chop = resampled (cut, sourceRate / sr * std::pow (2.0, p.tune / 12.0)); }
    const long D = (long) chop[0].size(), edge = std::min (D / 4, (long) (0.002 * sr));
    for (auto& c : chop) for (long i = 0; i < edge; ++i) { const float f = (float) i / edge; c[(size_t) i] *= f; c[(size_t) (D - 1 - i)] *= f; }
    { const double pk = peakOf (chop); if (pk < 1e-6) { for (auto& a : res.audio) a.assign ((size_t) L, 0.0f); res.length = L; res.dropAt = p.type == Downlifter ? 0 : L; return res; } for (auto& c : chop) for (auto& v : c) v = (float) (v / pk); }
    const auto mono = monoOf (chop);

    // PITCH: how far into the tail each moment of the riser reads (the drop end stays put)
    std::vector<double> into ((size_t) L); { double at = 0;
        for (long i = L - 1; i >= 0; --i) { into[(size_t) i] = at; at += std::pow (2.0, pitchSt (laneAt (p.lane[Pitch], (double) i / L)) / 12.0); } }
    const long need = (long) into[0] + 64;

    // the space, and where its loudest moment is: the hit is everything before that
    const bool drone = p.type == Drone; const double fall = drone ? 0.0 : p.rise;
    const long irLen = need + D + (long) (0.1 * sr); Stereo wet = convolve (mono, space (irLen, sr, fall * irLen / std::max (1L, need), p.tone, p.grain, p.seed), irLen);
    if (p.shimmer > 0.005f)
    {   const auto up = resampled (chop, 2.0); const auto w2 = convolve (monoOf (up), space (irLen, sr, fall * irLen / std::max (1L, need), p.tone, p.grain, p.seed + 7919), irLen);
        const float g = 1.3f * p.shimmer; for (int c = 0; c < 2; ++c) for (long i = 0; i < irLen; ++i) wet[(size_t) c][(size_t) i] += g * w2[(size_t) c][(size_t) i]; }
    long top = 0; { const long w = std::max (8L, (long) (0.02 * sr)); double e = 0, best = -1; const long upTo = std::min (irLen, D + (long) (0.08 * sr));
        for (long i = 0; i < upTo; ++i) { e += wet[0][(size_t) i] * wet[0][(size_t) i] + wet[1][(size_t) i] * wet[1][(size_t) i]; if (i >= w) e -= wet[0][(size_t) (i - w)] * wet[0][(size_t) (i - w)] + wet[1][(size_t) (i - w)] * wet[1][(size_t) (i - w)]; if (e > best) { best = e; top = i; } }
        if (drone) top = std::min (irLen - need - 1, D); }
    { const double pk = peakOf (wet, top, std::min (irLen, top + (long) (0.25 * sr))); const float g = (float) (0.8 / std::max (1e-9, pk)); for (auto& c : wet) for (auto& v : c) v *= g; }

    // tail time: the space without its hit, the hit itself if it is wanted, the echoes on the grid
    auto build = [&] (float wash) { res.echoAt.clear();
    Stereo tail; for (int c = 0; c < 2; ++c) { tail[(size_t) c].assign ((size_t) need, 0.0f); for (long i = 0; i < need && top + i < irLen; ++i) tail[(size_t) c][(size_t) i] = wash * wet[(size_t) c][(size_t) (top + i)]; }
    if (p.hit > 0.005f) for (int c = 0; c < 2; ++c) for (long i = 0; i < D && i < need; ++i) tail[(size_t) c][(size_t) i] += p.hit * chop[(size_t) c][(size_t) i];
    if (p.echo)
        for (double b : echoGrid (beats, p.echoBeats, p.speed))
        {   const long at = L - (long) std::llround (b / beats * L0); if (at < 0 || at >= L) continue;
            const double x = (double) at / L; res.echoAt.push_back (x);
            const long f = (long) std::llround (into[(size_t) at]); const float g = (float) std::pow (10.0, (p.echoDb - (drone ? 0.0 : 0.45 * p.rise * (1 - x))) / 20);
            // the word itself: forwards from its beat, or backwards into it
            for (int c = 0; c < 2; ++c) for (long i = 0; i < D; ++i) { const long j = p.forward != (p.type == Downlifter) ? f - i : f + i;   /* a downlifter is turned round once more */ if (j >= 0 && j < need) tail[(size_t) c][(size_t) j] += g * chop[(size_t) c][(size_t) i]; }
            // and its own small swell up to that beat
            const long sw = (long) (1.5 * p.echoBeats / beats * L0), on = (long) (0.004 * sr);
            for (int c = 0; c < 2; ++c) for (long i = 0; i < sw && f + i < need && top + i < irLen; ++i) tail[(size_t) c][(size_t) (f + i)] += wash * 0.6f * g * wet[(size_t) c][(size_t) (top + i)] * (1.0f - (float) i / sw) * (i < on ? (float) i / on : 1.0f); }

    // turned round, with the pitch lane, then the other lanes
    Stereo y; for (auto& c : y) c.resize ((size_t) L);
    for (long i = 0; i < L; ++i)
    {   const double at = into[(size_t) i], rate = i > 0 ? into[(size_t) (i - 1)] - at : 1.0;
        for (int c = 0; c < 2; ++c) y[(size_t) c][(size_t) i] = std::abs (rate - 1.0) < 1e-9 && std::abs (at - std::round (at)) < 1e-6 ? tail[(size_t) c][(size_t) std::llround (at)] : readSinc (tail[(size_t) c], at, rate); }
    return y; };
    // less of the space makes the riser quieter, not only drier: it is measured against the sound with all of it
    double full = 0, less = 1; const float wash = std::clamp (p.wash, 0.0f, 2.0f); if (wash < 1) full = peakOf (build (1));
    Stereo y = build (wash); { const double pk = peakOf (y); if (full > 1e-9) less = std::min (1.0, pk / full); if (pk > 1e-9) for (auto& c : y) for (auto& v : c) v = (float) (v / pk * less); }
    if (p.noiseType != NoNoise)
    {   // as loud in all as each other: white, or pink (three poles that follow -3 dB an octave within a fraction of a dB); at 0 dB its peaks are about as high as the riser's
        Rng r (p.seed + 104729); double b[2][3] {}; const double up = drone ? 0.0 : p.rise / 20 * std::log (10.0), g0 = 0.25 * std::pow (10.0, p.noiseDb / 20);
        const double wr = 48000 / sr, k0 = std::pow (0.99765, wr), k1 = std::pow (0.96300, wr), k2 = std::pow (0.57000, wr);
        double e = 0; std::vector<float> n[2]; for (int c = 0; c < 2; ++c) { n[c].resize ((size_t) L); for (long i = -(long) (0.5 * sr); i < L; ++i)
        {   double w = r.gauss(); if (p.noiseType == Pink) { auto* z = b[c]; z[0] = k0 * z[0] + 0.0990460 * wr * w; z[1] = k1 * z[1] + 0.2965164 * wr * w; z[2] = k2 * z[2] + 1.0526913 * wr * w; w = z[0] + z[1] + z[2] + 0.1848 * w; }
            if (i >= 0) { n[c][(size_t) i] = (float) w; e += w * w; } } }
        const double g = g0 / std::sqrt (std::max (1e-12, e / (2.0 * L)));
        for (int c = 0; c < 2; ++c) for (long i = 0; i < L; ++i) y[(size_t) c][(size_t) i] += (float) (g * n[c][(size_t) i] * std::exp (-up * (1 - (double) i / L)));
    }
    const double before = peakOf (y);
    shape (y, sr, p.lowCut, [&] (int k, long i) { return laneAt (p.lane[(size_t) k], (double) i / L); });
    {   const bool dn = p.type == Downlifter; if (dn) for (auto& c : y) std::reverse (c.begin(), c.end());
        for (int k = 0; k < kFx; ++k) effect (y, k, p.fx[(size_t) k], sr, L0 / beats, ! dn);
        if (dn) for (auto& c : y) std::reverse (c.begin(), c.end()); }
    {   const double pk = peakOf (y); const float g = (float) (0.708 * std::min (1.0, less < 1 ? before : 1.0) / std::max (1e-9, pk));                   // -3 dBFS at its loudest
        const long in = drone ? (long) (0.08 * L) : std::min (L / 8, (long) (0.03 * sr)), out = drone ? in : std::min (L / 8, (long) (0.003 * sr));
        for (auto& c : y) for (long i = 0; i < L; ++i) c[(size_t) i] *= g * (i < in ? (float) i / in : 1.0f) * (L - 1 - i < out ? (float) (L - 1 - i) / out : 1.0f); }
    if (p.type == Downlifter) { for (auto& c : y) std::reverse (c.begin(), c.end()); for (auto& e : res.echoAt) e = 1 - e; }

    // what happens at the drop: the sample as it is tuned, the impact, or both; then echoes and reverb of it
    Stereo end; const bool withSample = p.drop == TheSample || p.drop == Both, withHit = p.drop == Impact || p.drop == Both;
    if (withSample || withHit)
    {   const float gs = withSample ? (float) (0.84 * std::pow (10.0, p.dropDb / 20)) : 0.0f, gh = withHit ? (float) (0.84 * std::pow (10.0, p.hitDb / 20)) : 0.0f;
        const long nh = withHit ? (long) (1.15 * p.hitSecs * sr) : 0, dry = std::max (withSample ? D : 0L, nh); Stereo hit; for (auto& c : hit) c.assign ((size_t) nh, 0.0f);
        if (withHit)
        {   double ph = 0, lp[2] {}; Rng r (p.seed + 5); const double fall = 6.9 / std::max (0.05f, p.hitSecs);
            for (long i = 0; i < nh; ++i)
            {   const double t = i / sr, hz = p.hitHz * (1 + 5 * p.punch * std::exp (-t * 26)); ph += hz / sr; const double sub = std::tanh (1.7 * std::sin (2 * kPi * ph) * std::exp (-t * fall)) * std::min (1.0, t / 0.0015);
                const double a = 1 - std::exp (-2 * kPi * (350 + 11000 * std::exp (-t * 2.2 * fall)) / sr), ne = 2.2 * p.noise * std::exp (-t * 0.9 * fall) * std::min (1.0, t / 0.001);
                for (int c = 0; c < 2; ++c) { lp[c] += a * (r.gauss() * ne - lp[c]); hit[(size_t) c][(size_t) i] = (float) (0.9 * sub + 0.45 * lp[c] + 0.5 * p.punch * r.bi() * std::exp (-t * 220)); } }
            const double pk = std::max (1e-9, peakOf (hit)); for (auto& c : hit) for (auto& v : c) v = (float) (v / pk); }
        // the echoes: left and right in turn, each a little darker than the one before
        const double beat = L0 / beats, gap = std::max (0.02 * sr, p.delayBeats * beat); const long most = (long) (14 * sr);
        int taps = 0; if (p.delay > 0.005f) { double g = p.delay; while (g > 0.003 && taps < 64 && (taps + 1) * gap < 11 * sr) { ++taps; g *= 0.95 * p.delayFeed; } }
        const long rv = p.verb > 0.005f ? (long) (p.verbSecs * sr) : 0, all = std::min (most, (long) std::llround (taps * gap) + dry + rv + 1);
        Stereo hitDry; for (int c = 0; c < 2; ++c)
        {   auto& h = hitDry[(size_t) c]; h.resize ((size_t) dry); for (long i = 0; i < dry; ++i) h[(size_t) i] = (withSample && i < D ? gs * chop[(size_t) c][(size_t) i] : 0.0f) + (i < nh ? gh * hit[(size_t) c][(size_t) i] : 0.0f); }
        const double pd = std::max (1e-9, peakOf (hitDry)); if (pd > 0.9) for (auto& c : hitDry) for (auto& v : c) v = (float) (v * 0.9 / pd);
        // PITCH after the drop: `src` says where in the sound each moment reads (the echoes are put where they still land on the grid)
        const bool bent = ! plain (p.after[Pitch], 0.5f); std::vector<double> src;
        auto put = [&] (long all) { auto where = [&] (double t) { return src.empty() ? (long) std::llround (t) : (long) std::llround (src[(size_t) std::min ((long) src.size() - 1, (long) std::llround (t))]); };
        for (int c = 0; c < 2; ++c) { end[(size_t) c].assign ((size_t) all, 0.0f); for (long i = 0; i < std::min (dry, all); ++i) end[(size_t) c][(size_t) i] = hitDry[(size_t) c][(size_t) i]; }
        if (taps > 0 || rv > 0)
        {   Stereo from = hitDry; if (withHit) for (auto& c : from) { Svf h; h.set (110, sr, 0.707); for (auto& v : c) v = (float) h.high (v); }     // (the boom itself hits once, clean)
            for (auto& c : from) for (long i = 0, f = std::min (dry / 4, (long) (0.01 * sr)); i < f; ++i) c[(size_t) (dry - 1 - i)] *= (float) i / f;
            Stereo wet; if (rv > 0)
            {   std::vector<float> m = monoOf (from); if ((long) m.size() > (long) (1.5 * sr)) m.resize ((size_t) (1.5 * sr)); wet = convolve (m, space (rv, sr, 60, p.tone, 0, p.seed + 31), std::min (all, rv + (long) m.size()));
                const float g = (float) (1.1 * p.verb * std::min (0.9, pd) / std::max (1e-9, peakOf (wet))); for (auto& c : wet) for (auto& v : c) v *= g; }
            auto add = [&] (const Stereo& x, long at, float gl, float gr) { for (int c = 0; c < 2; ++c) { const float g = c ? gr : gl; for (long i = 0; i < (long) x[(size_t) c].size() && at + i < all; ++i) end[(size_t) c][(size_t) (at + i)] += g * x[(size_t) c][(size_t) i]; } };
            if (rv > 0) add (wet, 0, 1, 1);
            Stereo echo = from; float g = p.delay;
            for (int k = 1; k <= taps; ++k, g *= 0.95f * p.delayFeed)
            {   const double lp = 1 - std::exp (-2 * kPi * 7000 / sr); for (auto& c : echo) { double s = 0; for (auto& v : c) { s += lp * (v - s); v = (float) s; } }
                const long at = where (k * gap); const float l = k & 1 ? 1.0f : 0.45f, r = k & 1 ? 0.45f : 1.0f; add (echo, at, g * l, g * r); if (rv > 0) add (wet, at, 0.7f * g * l, 0.7f * g * r); } }
        };
        auto calm = [&] { const double pe = peakOf (end); if (pe > 0.95) for (auto& c : end) for (auto& v : c) v = (float) (v * 0.95 / pe); };
        auto trim = [&] (long least) {
        long last = 0; for (auto& c : end) for (long i = (long) c.size() - 1; i > last; --i) if (std::abs (c[(size_t) i]) > 0.0007f) { last = i; break; }      // over once it is under -63 dB
        for (auto& c : end) c.resize ((size_t) std::min ((long) c.size(), std::max (least, last + (long) (0.03 * sr)))); };
        put (all); calm(); trim (0); const long T = (long) end[0].size(); res.tail = T;
        auto lane = [&] (int k, long i) { return laneAt (p.after[(size_t) k], i / beat, T / beat); };
        if (bent)
        {   double at = 0; for (long i = 0; i < most && (i < T || at < T); ++i) { src.push_back (at); at += std::pow (2.0, pitchSt (lane (Pitch, i)) / 12.0); }
            const long n = (long) src.size(); put (std::max (all, std::min ((long) (56 * sr), (long) at + 64))); Stereo out;
            for (int c = 0; c < 2; ++c) { out[(size_t) c].resize ((size_t) n); for (long i = 0; i < n; ++i) { const double rate = i + 1 < n ? src[(size_t) i + 1] - src[(size_t) i] : 1.0; out[(size_t) c][(size_t) i] = readSinc (end[(size_t) c], src[(size_t) i], rate); } }
            end = std::move (out); calm(); trim (T); }
        if (! (plain (p.after[Volume], 1) && plain (p.after[Filter], 1) && plain (p.after[Width], 0.5f) && plain (p.after[Grit], 0))) { shape (end, sr, 0, lane); calm(); } }
    res.length = L; res.dropAt = p.type == Downlifter ? 0 : L;
    const long all = std::max (L, res.dropAt + (long) end[0].size());
    for (auto& a : res.audio) a.assign ((size_t) all, 0.0f);
    const float og = (float) std::pow (10.0, p.outDb / 20);
    for (int c = 0; c < 2; ++c)
    {   auto& a = res.audio[(size_t) c]; for (long i = 0; i < L; ++i) a[(size_t) i] = y[(size_t) c][(size_t) i];
        const long n = (long) end[(size_t) c].size(), fo = (long) (0.02 * sr); for (long i = 0; i < n; ++i) a[(size_t) (res.dropAt + i)] += end[(size_t) c][(size_t) i] * (n - 1 - i < fo ? (float) (n - 1 - i) / fo : 1.0f);
        for (auto& v : a) v *= og; }
    const double pk = peakOf (res.audio); if (pk > 0.98) { const float g = (float) (0.98 / pk); for (auto& a : res.audio) for (auto& v : a) v *= g; }   // never over
    return res;
}
}
