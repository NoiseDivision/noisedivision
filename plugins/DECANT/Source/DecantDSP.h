// DECANT's engine, without JUCE. A finished song and its four stems in; a CHANGE to the song out:
//      out = song + sum_j ( g_j * shaped_j - stem_j )
// shaped_j is stem j through its gentle EQ and the dips that make room for the others. With every setting at zero
// the output is the song exactly, so the separation's flaws only show in proportion to what is changed.
//
// Making room comes before boosting. When a stem should come forward, the others first step back where it lives
// (one band around its home frequency) and only while it plays, up to ROOM LIMIT. Only what is still missing after
// that becomes a lift of the stem itself. A stem that is too loud is turned down.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace dc
{
static constexpr int kStems = 4;                                   // the separator's order
static constexpr const char* kNames[kStems] = { "DRUMS", "BASS", "OTHER", "VOCALS" };
static constexpr double kPi = 3.14159265358979323846;
static constexpr int kHomeBands = 8;                               // where a stem can live: octaves from 80 Hz
static constexpr double kHomeHz[kHomeBands] = { 80, 160, 315, 630, 1250, 2500, 5000, 10000 };
static constexpr int kEqBands = 5;                                 // the gentle EQ: shelf, three bells, shelf
static constexpr double kEqHz[kEqBands] = { 120, 400, 1200, 3500, 8000 };
static constexpr int kHop = 1024;                                  // the dips follow a stem's activity at this step

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

// ---------------------------------------------------------------- filters
struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
inline Coefs peak (double sr, double hz, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * std::min (hz, 0.45 * sr) / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al / A;
    return { (1 + al * A) / a0, -2 * c / a0, (1 - al * A) / a0, -2 * c / a0, (1 - al / A) / a0 };
}
inline Coefs shelf (double sr, double hz, double db, bool high)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * std::min (hz, 0.45 * sr) / sr, c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
    if (high) { const double a0 = (A + 1) - (A - 1) * c + sq;
        return { A * ((A + 1) + (A - 1) * c + sq) / a0, -2 * A * ((A - 1) + (A + 1) * c) / a0, A * ((A + 1) + (A - 1) * c - sq) / a0, 2 * ((A - 1) - (A + 1) * c) / a0, ((A + 1) - (A - 1) * c - sq) / a0 }; }
    const double a0 = (A + 1) + (A - 1) * c + sq;
    return { A * ((A + 1) - (A - 1) * c + sq) / a0, 2 * A * ((A - 1) - (A + 1) * c) / a0, A * ((A + 1) - (A - 1) * c - sq) / a0, -2 * ((A - 1) + (A + 1) * c) / a0, ((A + 1) + (A - 1) * c - sq) / a0 };
}
inline Coefs bandpass (double sr, double hz, double q)
{
    const double w = 2 * kPi * std::min (hz, 0.45 * sr) / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    return { al / a0, 0, -al / a0, -2 * c / a0, (1 - al) / a0 };
}
struct Biquad
{
    Coefs k; double z1 = 0, z2 = 0;
    inline double run (double x) { const double y = k.b0 * x + z1; z1 = k.b1 * x - k.a1 * y + z2; z2 = k.b2 * x - k.a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
};

// K weighting (BS.1770), one channel
struct KFilter
{
    Biquad a, b;
    explicit KFilter (double sr)
    {
        { const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan (kPi * f0 / sr);
          const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
          a.k = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
        { const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / sr), a0 = 1 + K / Q + K * K;
          b.k = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    }
    inline double run (double x) { return b.run (a.run (x)); }
};

// ---------------------------------------------------------------- audio held in memory
// A song and its stems: each channel-interleaved stereo, all the same length, at one rate.
struct Song
{
    double sr = 44100; long n = 0; double bpm = 0;        // bpm: the song's own tempo (0: none found)
    std::vector<float> mix;
    std::array<std::vector<float>, kStems> stem;
    bool ready() const { return n > 0 && (long) mix.size() >= 2 * n; }
};

// ---------------------------------------------------------------- the song's tempo
// From the song's onsets: the rises in level in three bands (lows, mids, highs), 200 times a second; the beat period whose
// grid of beats lines up best with them over the whole song, searched from 80 to 180 BPM (house 124-128, dubstep 140, drum &
// bass 170-175 all fall inside; when 2, 3/2, 4/3 or 5/4 times the tempo fits nearly as well, the faster one is taken), first in 0.25 BPM steps,
// then to 0.01 BPM.
// Returns 0 when the song is too short (under 6 s) or has no steady beat (the best grid hardly beats the average).
inline double estimateBpmOnce (const float* interleaved, long n, double sr)
{
    if (n < (long) (6 * sr)) return 0;
    const int hop = std::max (1, (int) std::lround (sr / 200)); const double fps = sr / hop;     // (the true frame rate: 44.1 kHz gives 200.45)
    const long F = n / hop;
    // three bands from one-pole splits, their frame energies in dB, the positive steps summed
    const double aLo = 1 - std::exp (-2 * kPi * 200 / sr), aHi = 1 - std::exp (-2 * kPi * 2500 / sr);
    double lp = 0, lp2 = 0; std::vector<double> e[3]; for (auto& v : e) v.assign ((size_t) F, 0.0);
    for (long f = 0; f < F; ++f)
    {   double b[3] = { 0, 0, 0 };
        for (int i = 0; i < hop; ++i)
        {   const long k = f * hop + i; const double x = 0.5 * (interleaved[2 * k] + interleaved[2 * k + 1]);
            lp += aLo * (x - lp); lp2 += aHi * (x - lp2);
            const double lo = lp, mid = lp2 - lp, hi = x - lp2; b[0] += lo * lo; b[1] += mid * mid; b[2] += hi * hi; }
        for (int j = 0; j < 3; ++j) e[(size_t) j][(size_t) f] = 10 * std::log10 (b[j] / hop + 1e-10); }
    std::vector<double> o ((size_t) F, 0.0);
    const double w[3] = { 2.0, 1.0, 0.5 };                                     // (the lows carry the beat; hats only fill it in)
    for (long f = 1; f < F; ++f) for (int j = 0; j < 3; ++j) o[(size_t) f] += w[j] * std::max (0.0, e[(size_t) j][(size_t) f] - e[(size_t) j][(size_t) f - 1]);
    // remove the slow trend (1 s average) so loud and quiet parts count alike
    { std::vector<double> c ((size_t) F + 1, 0.0); for (long f = 0; f < F; ++f) c[(size_t) f + 1] = c[(size_t) f] + o[(size_t) f];
      const long W = (long) fps / 2; std::vector<double> d ((size_t) F);
      for (long f = 0; f < F; ++f) { const long a = std::max (0L, f - W), b = std::min (F, f + W + 1); d[(size_t) f] = std::max (0.0, o[(size_t) f] - (c[(size_t) b] - c[(size_t) a]) / (double) (b - a)); }
      o.swap (d); }
    auto at = [&] (double t) { const long i = (long) t; const double fr = t - i; return i + 1 < F ? o[(size_t) i] * (1 - fr) + o[(size_t) i + 1] * fr : 0.0; };
    // how well a beat grid of this period fits: the best phase's average onset on the beats, over the average onset
    double mean = 0; for (double v : o) mean += v; mean /= (double) F; if (mean <= 0) return 0;
    auto fit = [&] (double bpm)
    {   const double P = fps * 60.0 / bpm; const int phases = 48; double best = 0;
        for (int q = 0; q < phases; ++q)
        {   double sum = 0; long cnt = 0;
            for (double t = P * q / phases; t < F - 1; t += P) { sum += at (t) + 0.5 * at (t + 0.5 * P); ++cnt; }   // (the half-beats count half: an eighth-note grid fits a song, a dotted one less)
            if (cnt > 0) best = std::max (best, sum / cnt); }
        return best / mean; };
    double bestB = 0, bestS = 0; std::vector<double> all;
    for (double b = 80; b < 180; b += 0.25) { const double sc = fit (b); all.push_back (sc); if (sc > bestS) { bestS = sc; bestB = b; } }
    std::nth_element (all.begin(), all.begin() + (long) all.size() / 2, all.end()); const double median = all[all.size() / 2];
    // a grid at half the tempo fits every other beat just as well: when double the tempo fits nearly as well, it is the tempo
    // and a grid that lands on every second, third, fourth or fifth beat of a faster one (common in breakdowns): when the faster
    // one fits nearly as well, it is the tempo
    for (bool changed = true; changed; )
    {   changed = false;
        for (double r : { 2.0, 1.5, 4.0 / 3.0, 1.25 })
            if (bestB * r < 180 && fit (bestB * r) > 0.85 * bestS) { bestB *= r; bestS = fit (bestB); changed = true; break; } }
    for (double step : { 0.05, 0.01 })
    {   const double c = bestB; for (double b = c - 5 * step; b <= c + 5 * step + 1e-9; b += step) { const double sc = fit (b); if (sc > bestS) { bestS = sc; bestB = b; } } }
    return bestS > 1.5 * median ? bestB : 0;
}


// over a whole song: the tempo of each 20 s stretch (every 10 s), and the one most stretches agree on (within 0.5 %); a
// breakdown or an intro without drums can mislead one stretch, not the song
inline double estimateBpm (const float* interleaved, long n, double sr)
{
    const long win = (long) (20 * sr), hop = (long) (10 * sr);
    if (n <= win + hop / 2) return estimateBpmOnce (interleaved, n, sr);
    std::vector<double> est;
    for (long a = 0; a + win <= n; a += hop) { const double b = estimateBpmOnce (interleaved + 2 * a, win, sr); if (b > 0) est.push_back (b); }
    if (est.empty()) return 0;
    double best = 0; size_t most = 0;
    for (double c : est)
    {   std::vector<double> agree; for (double b : est) if (std::abs (b / c - 1) < 0.005) agree.push_back (b);
        if (agree.size() > most) { most = agree.size(); std::sort (agree.begin(), agree.end()); best = agree[agree.size() / 2]; } }
    return best;
}

// ---------------------------------------------------------------- loudness bookkeeping
// For each 400 ms block, the K-weighted energies and cross terms of the song and its four stems (a 5 x 5 Gram
// matrix): the loudness of ANY set of stem gains can then be worked out exactly without touching the audio again.
struct Measure
{
    double sr = 44100; int block = 17640; int frames = 0;
    std::vector<std::array<double, 25>> gram;
    std::vector<KFilter> f; std::array<double, 25> cur {}; int fill = 0;

    // fed piece by piece (begin, push..., finish), or all at once with run()
    void begin (double rate)
    {
        sr = rate; block = std::max (1, (int) std::lround (0.4 * sr)); frames = 0; gram.clear(); fill = 0; cur = {};
        f.assign (10, KFilter (sr));
    }
    void push (const float* mix, const std::array<const float*, kStems>& st, long n)
    {
        for (long i = 0; i < n; ++i)
        {
            double v[2][5];
            for (int c = 0; c < 2; ++c) { v[c][0] = f[(size_t) c].run (mix[2 * i + c]); for (int s = 0; s < kStems; ++s) v[c][s + 1] = f[(size_t) (2 + 2 * s + c)].run (st[(size_t) s][2 * i + c]); }
            for (int c = 0; c < 2; ++c) for (int r = 0; r < 5; ++r) for (int k = r; k < 5; ++k) cur[(size_t) (r * 5 + k)] += v[c][r] * v[c][k];
            if (++fill == block) { for (int r = 0; r < 5; ++r) for (int k = 0; k < r; ++k) cur[(size_t) (r * 5 + k)] = cur[(size_t) (k * 5 + r)];
                                   gram.push_back (cur); cur = {}; fill = 0; ++frames; }
        }
    }
    void finish() { f.clear(); }
    void run (const float* mix, const std::array<const float*, kStems>& st, long n, double rate) { begin (rate); push (mix, st, n); finish(); }
    struct Levels { double mix, stem[kStems]; };
    // loudness (LUFS, ungated) of song + sum (g - 1) stem, and of each stem times its gain
    Levels levels (const double* gain) const
    {
        double v[5] = { 1, gain[0] - 1, gain[1] - 1, gain[2] - 1, gain[3] - 1 }, em = 0, es[kStems] {};
        for (const auto& G : gram)
        {   for (int r = 0; r < 5; ++r) for (int k = 0; k < 5; ++k) em += v[r] * v[k] * G[(size_t) (r * 5 + k)];
            for (int s = 0; s < kStems; ++s) es[s] += gain[s] * gain[s] * G[(size_t) ((s + 1) * 6)]; }
        const double n = std::max (1.0, (double) frames * block);
        Levels L; L.mix = -0.691 + 10 * std::log10 (em / n + 1e-20);
        for (int s = 0; s < kStems; ++s) L.stem[s] = -0.691 + 10 * std::log10 (es[s] / n + 1e-20);
        return L;
    }
};

// ---------------------------------------------------------------- peak guard
// Keeps the output out of the red: when DECANT's changes would take the peaks above the song's own (over the last 3 s,
// and never above 0 dBFS), the whole output comes down by the difference: quickly (10 ms) down, slowly (1.5 s) back up.
// It only ever turns down; a quieter result stays quieter.
struct PeakGuard
{
    void prepare (double rate)
    {   blk = std::max (1, (int) std::lround (0.01 * rate));
        down = 1.0 - std::exp (-1.0 / (0.01 * rate)); up = 1.0 - std::exp (-1.0 / (1.5 * rate)); off = 1.0 - std::exp (-1.0 / (0.02 * rate)); reset(); }
    void reset() { inPk.assign (300, 0.0f); outPk.assign (300, 0.0f); at = 0; fill = 0; curIn = curOut = 0; g = gTo = 1; }
    // ref: the song as it came in, at the same moments as L / R (which are turned in place when `apply`)
    void process (const float* refL, const float* refR, float* L, float* R, int n, bool on, bool apply, float* gains = nullptr)
    {
        if (inPk.empty()) return;
        if (on && ! apply)                                           // only the change heard (DELTA): held as it is, so letting go of
        {   if (gains != nullptr) std::fill (gains, gains + n, (float) g);   // DELTA brings back exactly the level it left
            return; }
        for (int i = 0; i < n; ++i)
        {
            curIn = std::max ({ curIn, std::abs (refL[i]), std::abs (refR[i]) }); curOut = std::max ({ curOut, std::abs (L[i]), std::abs (R[i]) });
            if (++fill == blk)
            {   inPk[(size_t) at] = curIn; outPk[(size_t) at] = curOut; at = (at + 1) % (int) inPk.size(); curIn = curOut = 0; fill = 0;
                float pi = 0, po = 0; for (size_t j = 0; j < inPk.size(); ++j) { pi = std::max (pi, inPk[j]); po = std::max (po, outPk[j]); }
                const double ceil = std::min (1.0, (double) pi);
                gTo = po > 1e-6f && po > ceil ? std::max (0.0625, ceil / po) : 1.0; }
            if (! on) { gTo = 1; std::fill (inPk.begin(), inPk.end(), 0.0f); std::fill (outPk.begin(), outPk.end(), 0.0f); }
            g += (! on ? off : gTo < g ? down : up) * (gTo - g);           // (off, or passing the song through: back to 0 dB in 20 ms)
            if (apply) { L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g); }
            if (gains != nullptr) gains[i] = (float) g;
        }
    }
    double gainDb() const { return 20 * std::log10 (g); }
private:
    double down = 0, up = 0, off = 0, g = 1, gTo = 1; float curIn = 0, curOut = 0; int blk = 441, fill = 0, at = 0;
    std::vector<float> inPk, outPk;
};

// ---------------------------------------------------------------- sections
// The song's arrangement: intro, verse, chorus, breakdown, drop... not every fill. Where the stems' balance over the 8 s
// before a moment differs from the 8 s after it (each stem's share of the song, LU, summed over the four), the strongest
// changes start sections: each at least 16 bars from the next (12 to 20 s; 16 s if the tempo is unknown) and over
// 6 LU. Then neighbours that sound alike (under 5 LU apart) are joined, and the closest ones until there is about one
// section per 40 s. Returns the first 400 ms block of each section (always 0 first).
inline std::vector<int> findSections (const Measure& m, double bpm = 0)
{
    std::vector<int> starts { 0 };
    const int F = m.frames, W = 20;                                  // 20 blocks = 8 s
    if (F < 3 * W) return starts;
    const double blockSec = (double) m.block / m.sr;
    const double gapSec = bpm > 0 ? std::clamp (16 * 4 * 60.0 / bpm, 12.0, 20.0) : 16.0;
    const int gap = std::max (W, (int) std::lround (gapSec / blockSec));
    std::vector<std::array<double, 5>> c ((size_t) F + 1);           // running sums of the song's and each stem's energy
    for (int i = 0; i < F; ++i) for (int k = 0; k < 5; ++k) c[(size_t) i + 1][(size_t) k] = c[(size_t) i][(size_t) k] + m.gram[(size_t) i][(size_t) (k * 6)];
    auto shareOf = [&] (int a, int b, int k) { const double mix = c[(size_t) b][0] - c[(size_t) a][0], st = c[(size_t) b][(size_t) k + 1] - c[(size_t) a][(size_t) k + 1];
                                               return std::max (-30.0, 10 * std::log10 ((st + 1e-20) / (mix + 1e-20))); };
    auto apart = [&] (int a0, int a1, int b0, int b1) { double d = 0; for (int k = 0; k < kStems; ++k) d += std::abs (shareOf (a0, a1, k) - shareOf (b0, b1, k)); return d; };
    std::vector<double> nov ((size_t) F, 0.0);
    for (int i = W; i + W <= F; ++i) nov[(size_t) i] = apart (i - W, i, i, i + W);
    // the strongest changes first, each at least `gap` from the ones already taken and from the ends
    std::vector<int> order; for (int i = W; i + W <= F; ++i) if (nov[(size_t) i] >= 6.0) order.push_back (i);
    std::sort (order.begin(), order.end(), [&] (int a, int b) { return nov[(size_t) a] > nov[(size_t) b]; });
    for (int i : order)
    {   bool clear = F - i >= gap / 2 && i >= gap / 2; for (int t : starts) if (std::abs (t - i) < gap) clear = false;
        if (clear) starts.push_back (i); }
    std::sort (starts.begin(), starts.end());
    // join neighbours that sound alike, then the closest pairs until there are about as many sections as 40 s stretches
    const int most = std::max (2, (int) std::lround (F * blockSec / 40.0));
    while (starts.size() > 1)
    {   double best = 1e30; size_t at = 0;
        for (size_t j = 1; j < starts.size(); ++j)
        {   const int a0 = starts[j - 1], a1 = starts[j], b1 = j + 1 < starts.size() ? starts[j + 1] : F;
            const double d = apart (a0, a1, a1, b1); if (d < best) { best = d; at = j; } }
        if (best >= 5.0 && (int) starts.size() <= most) break;
        starts.erase (starts.begin() + (long) at); }
    return starts;
}
// The loudness record of blocks [a, b) only
inline Measure partOf (const Measure& m, int a, int b)
{
    Measure p; p.sr = m.sr; p.block = m.block; a = std::clamp (a, 0, m.frames); b = std::clamp (b, a, m.frames);
    p.gram.assign (m.gram.begin() + a, m.gram.begin() + b); p.frames = b - a; return p;
}

// Each stem against the whole song, in LU (VOCALS -5.6: the vocals alone are 5.6 LU under the song).
struct Balance { double rel[kStems] {}; };
inline Balance balanceOf (const Measure& m, const double* gain)
{
    const auto L = m.levels (gain); Balance b; for (int s = 0; s < kStems; ++s) b.rel[s] = L.stem[s] - L.mix; return b;
}
inline Balance balanceOf (const Measure& m) { const double one[kStems] = { 1, 1, 1, 1 }; return balanceOf (m, one); }

// The gains (dB) that put each stem where `target` has it, with the song kept as loud as it was. Solved a few times
// over, since lifting one stem also lifts the song it is measured against. `rangeDb` limits each gain.
inline std::array<double, kStems> solveGains (const Measure& m, const Balance& target, double rangeDb)
{
    std::array<double, kStems> gDb {}; double g[kStems] = { 1, 1, 1, 1 };
    const double one[kStems] = { 1, 1, 1, 1 }, before = m.levels (one).mix;
    for (int it = 0; it < 16; ++it)
    {
        const Balance now = balanceOf (m, g);
        for (int s = 0; s < kStems; ++s) { gDb[(size_t) s] = std::clamp (gDb[(size_t) s] + 0.8 * (target.rel[s] - now.rel[s]), -rangeDb, rangeDb); g[s] = dbToGain (gDb[(size_t) s]); }
        const double shift = before - m.levels (g).mix;
        for (int s = 0; s < kStems; ++s) { gDb[(size_t) s] = std::clamp (gDb[(size_t) s] + shift, -rangeDb, rangeDb); g[s] = dbToGain (gDb[(size_t) s]); }
    }
    return gDb;
}

// ---------------------------------------------------------------- style targets
// Where each stem usually sits against the whole song (LU), per style: a range, not a point. A stem inside its range
// is left where it is; one outside is moved to the nearer edge. FIRST MEASUREMENTS (Dec 2026): songs separated
// and measured the way DECANT measures; a style backed by one song gets a wide range; Hip-hop (12 songs), Drum & bass, Dubstep, House, Techno, Trance and UK garage (14 songs each): 10th-90th percentile, at least 1.5 LU either side. More
// songs per style. `free`: the stem is too rare in the style to aim at (left alone).
struct Style { const char* name; int songs; double lo[kStems], hi[kStems]; bool free[kStems]; };
static constexpr Style kStyles[] = {
    { "General", 23, { -12.9, -11.8, -13.9, -9.6 }, { -4.9, -3.8, -5.9, -1.6 }, { false, false, false, false } },
    { "Vocal-led", 1, { -14.9, -10.2, -11.6, -7.1 }, { -7.9, -3.2, -4.6, -0.5 }, { false, false, false, false } },
    { "Band", 14, { -12.4, -12.7, -7.1, -9.6 }, { -6.1, -7.8, -2.4, -4.8 }, { false, false, false, false } },
    { "Hip-hop", 12, { -8.1, -12.2, -15.6, -5.9 }, { -3.0, -4.8, -10.7, -2.9 }, { false, false, false, false } },
    { "Electronic", 7, { -5.7, -11.8, -16.6, -11.7 }, { -1.7, -5.8, -6.6, -5.9 }, { false, false, false, false } },
    { "Drum & bass", 14, { -6.0, -11.0, -14.8, -14.7 }, { -2.2, -4.8, -4.8, -6.9 }, { false, false, false, false } },
    { "Dubstep", 14, { -7.0, -12.4, -13.0, -14.2 }, { -2.1, -5.4, -5.4, -6.9 }, { false, false, false, false } },
    { "House", 14, { -7.0, -13.5, -14.1, -13.5 }, { -2.2, -5.5, -4.2, -4.8 }, { false, false, false, false } },
    { "UK garage", 14, { -4.8, -11.1, -15.8, -12.4 }, { -1.8, -5.0, -9.0, -6.3 }, { false, false, false, false } },
    { "Trance", 14, { -9.0, -14.8, -8.0, -13.0 }, { -2.7, -6.3, -3.0, -5.2 }, { false, false, false, false } },
    { "Techno", 14, { -4.0, -13.5, -15.0, -16.3 }, { -1.0, -6.4, -6.4, -9.4 }, { false, false, false, false } },
};
static constexpr int kNumStyles = (int) (sizeof (kStyles) / sizeof (kStyles[0]));

inline Balance styleTarget (const Balance& now, int style)
{
    Balance t = now; const Style& s = kStyles[std::clamp (style, 0, kNumStyles - 1)];
    for (int k = 0; k < kStems; ++k)
        if (! s.free[k] && now.rel[k] > -20.0)                     // a stem that is barely there is not lifted into a range
            t.rel[k] = std::clamp (now.rel[k], s.lo[k], s.hi[k]);
    return t;
}

// ---------------------------------------------------------------- what each stem is like
struct Profile
{
    std::array<double, kHomeBands> homeE {};                       // energy in each home band (relative)
    std::array<double, kEqBands> eqShareDb {};                     // tonal balance: each EQ band against the stem's total, dB
    int home = 4;                                                  // the band it lives in most, against the others
    std::vector<float> act;                                        // 0..1 per hop: playing in its home band (with a little look-ahead)
};

struct Analysis
{
    std::array<Profile, kStems> p;
    Measure m;                                                     // the song as it is
    Balance now;
    std::vector<float> overview;                                   // song level per ~1/600 of its length, 0..1, for the display
    std::vector<int> sections;                                     // the first loudness block of each section (findSections)

    void run (const Song& s)
    {
        m.run (s.mix.data(), { s.stem[0].data(), s.stem[1].data(), s.stem[2].data(), s.stem[3].data() }, s.n, s.sr);
        now = balanceOf (m);
        sections = findSections (m, s.bpm);
        const long hops = s.n / kHop + 1;
        for (int k = 0; k < kStems; ++k)
        {
            auto& P = p[(size_t) k]; P.homeE = {}; P.eqShareDb = {};
            std::array<Biquad, kHomeBands> hb {}; std::array<Biquad, kEqBands> eb {};
            for (int b = 0; b < kHomeBands; ++b) hb[(size_t) b].k = bandpass (s.sr, kHomeHz[b], 1.0);
            for (int b = 0; b < kEqBands; ++b) eb[(size_t) b].k = bandpass (s.sr, kEqHz[b], 0.9);
            double total = 1e-20; const float* x = s.stem[(size_t) k].data();
            for (long i = 0; i < s.n; i += 2)                        // every other frame is plenty for a profile
            {   const double v = 0.5 * (x[2 * i] + x[2 * i + 1]); total += v * v;
                for (int b = 0; b < kHomeBands; ++b) { const double y = hb[(size_t) b].run (v); P.homeE[(size_t) b] += y * y; }
                for (int b = 0; b < kEqBands; ++b) { const double y = eb[(size_t) b].run (v); P.eqShareDb[(size_t) b] += y * y; } }
            for (auto& e : P.eqShareDb) e = 10 * std::log10 (e / total + 1e-20);
        }
        // home: where the stem stands out most against the other three, among the bands that hold much of it
        for (int k = 0; k < kStems; ++k)
        {   auto& P = p[(size_t) k]; const double top = *std::max_element (P.homeE.begin(), P.homeE.end()); double best = -1e30;
            for (int b = 0; b < kHomeBands; ++b)
            {   if (P.homeE[(size_t) b] < 0.15 * top) continue;
                double others = 1e-20; for (int j = 0; j < kStems; ++j) if (j != k) others += p[(size_t) j].homeE[(size_t) b];
                const double score = 10 * std::log10 (P.homeE[(size_t) b] / others) + 3 * std::log10 (P.homeE[(size_t) b] / top + 1e-9);
                if (score > best) { best = score; P.home = b; } } }
        // activity in the home band, hop by hop
        for (int k = 0; k < kStems; ++k)
        {   auto& P = p[(size_t) k]; std::vector<double> db ((size_t) hops, -120.0);
            Biquad bp; bp.k = bandpass (s.sr, kHomeHz[P.home], 1.0); const float* x = s.stem[(size_t) k].data();
            for (long h = 0; h < hops; ++h)
            {   double e = 1e-20; const long a = h * kHop, b = std::min (s.n, a + kHop);
                for (long i = a; i < b; ++i) { const double y = bp.run (0.5 * (x[2 * i] + x[2 * i + 1])); e += y * y; }
                db[(size_t) h] = 10 * std::log10 (e / std::max (1L, b - a)); }
            std::vector<double> sorted = db; std::sort (sorted.begin(), sorted.end());
            const double ref = sorted[(size_t) std::min ((long) sorted.size() - 1, (long) (0.95 * (double) sorted.size()))];
            std::vector<float> a ((size_t) hops);
            for (long h = 0; h < hops; ++h) a[(size_t) h] = (float) std::clamp ((db[(size_t) h] - (ref - 30.0)) / 6.0, 0.0, 1.0);
            P.act.assign ((size_t) hops, 0.0f); float held = 0;
            for (long h = 0; h < hops; ++h)
            {   float want = 0; for (long d = 0; d < 4 && h + d < hops; ++d) want = std::max (want, a[(size_t) (h + d)]); // 3 hops (~70 ms) early
                held += (want > held ? 0.55f : 0.12f) * (want - held);                                                        // in over ~30 ms, out over ~0.2 s (44.1 k)
                P.act[(size_t) h] = held; } }
        overview.assign (600, 0.0f); double mx = 1e-9;
        for (int i = 0; i < 600; ++i)
        {   const long a = (long) ((double) s.n * i / 600), b = std::max (a + 1, (long) ((double) s.n * (i + 1) / 600)); double e = 0;
            for (long t = a; t < b; t += 4) e = std::max (e, (double) std::abs (s.mix[(size_t) (2 * t)]) + std::abs (s.mix[(size_t) (2 * t + 1)]));
            overview[(size_t) i] = (float) e; mx = std::max (mx, e); }
        for (auto& v : overview) v = (float) (v / mx);
    }
};

// ---------------------------------------------------------------- the plan: what is done to each stem
struct Settings
{
    double amount = 0.7;                                           // 0..1 of the way to the target
    double rangeDb = 6;                                            // the most any stem gain moves
    bool makeRoom = true; double roomLimitDb = 3;                  // how deep the others may dip
    bool gentleEq = true; double eqLimitDb = 2;
    std::array<double, kStems> trimDb {};                          // the user's own nudges on top of the target
    int style = -1;                                                // >= 0: aim at that style's ranges (kStyles)
    bool targetIsSong = false;                                     // MANUAL: the target is the song's own balance (each section's, by section)
    bool bySection = false; double sectionLimitDb = 3;             // each section its own balance, within this of the song's gains
    // the user's own section lines (song frames, after 0; empty: the ones DECANT found), and sections given another's
    // balance by hand (one per section, in order; `set` false: its own)
    std::vector<long> userStarts;
    struct Copy { bool set = false; std::array<double, kStems> gainDb {}; double levelDb = 0;
                  std::array<double, kStems> trimDb {};                     // the section's own trims, on top of the song's
                  double amount = -1, rangeDb = -1;                         // the section's own AMOUNT (0..1) and RANGE; below 0: the song's
                  bool own() const { return amount >= 0 || rangeDb >= 0; } };
    std::vector<Copy> copies;
};

struct Plan
{
    std::array<double, kStems> gainDb {};                          // the level change of each stem (before levelDb)
    double levelDb = 0;                                            // added to every stem: keeps the song as loud as it was
    std::array<double, kStems> roomDb {};                          // how deep the others dip for this stem (0: none)
    std::array<double, kStems> roomGotDb {};                       // what that dip gave it, heard in its band (dB)
    std::array<double, kStems> heardDb {};                         // its change as heard: room + gain
    std::array<int, kStems> home {};
    std::array<std::array<double, kEqBands>, kStems> eqDb {};
    Balance target, after;
    std::array<double, kStems> trimUsed {};                        // the trims this plan was worked out with
    double roomTotal = 0, boostTotal = 0, cutTotal = 0;
    struct Section { long start = 0; std::array<double, kStems> gainDb {}; double levelDb = 0; bool copied = false;
                     Balance now, target; std::array<double, kStems> heardDb {}, trimUsed {}; double amount = 0, rangeDb = 0; bool own = false; };   // (as the song's: what it is, aims at, gets)
    std::vector<Section> sections;                                 // by section: from each start (song frames) on; empty: one balance
    bool any() const
    {   for (int s = 0; s < kStems; ++s) { if (std::abs (gainDb[(size_t) s]) > 1e-4 || roomDb[(size_t) s] > 1e-4) return true;
            for (double e : eqDb[(size_t) s]) if (std::abs (e) > 1e-4) return true; }
        return false; }
};

// ---------------------------------------------------------------- the renderer (used live AND for measuring)
// Turns stems into shaped stems: gentle EQ, then a dip for every stem the others make room for, its depth following
// that stem's activity. One renderer per playback; state carries across blocks, reset on a jump.
class Renderer
{
public:
    void prepare (double rate) { sr = rate; clear(); }
    void setPlan (const Plan& p, const Analysis* a)
    {
        plan = p; an = a;
        for (int j = 0; j < kStems; ++j) for (int c = 0; c < 2; ++c)
            for (int b = 0; b < kEqBands; ++b)
                eq[(size_t) j][(size_t) c][(size_t) b].k = b == 0 ? shelf (sr, kEqHz[0], p.eqDb[(size_t) j][0], false)
                                                      : b == kEqBands - 1 ? shelf (sr, kEqHz[b], p.eqDb[(size_t) j][(size_t) b], true)
                                                      : peak (sr, kEqHz[b], 0.9, p.eqDb[(size_t) j][(size_t) b]);
    }
    void clear() { for (auto& a : eq) for (auto& b : a) for (auto& f : b) f.clear(); for (auto& a : dip) for (auto& b : a) for (auto& f : b) f.clear(); }

    // the shaped stems for frames [pos, pos + n), each written as interleaved stereo into out[j] (gain NOT applied)
    void shape (const Song& s, long pos, int n, std::array<float*, kStems> out)
    {
        for (int i0 = 0; i0 < n; i0 += kSub)
        {
            const int m = std::min (kSub, n - i0); const long at = pos + i0;
            updateDips (at);
            for (int j = 0; j < kStems; ++j)
            {   const float* x = s.stem[(size_t) j].data(); float* y = out[(size_t) j];
                for (int i = 0; i < m; ++i)
                {   const long t = at + i;
                    for (int c = 0; c < 2; ++c)
                    {   double v = (t >= 0 && t < s.n) ? x[2 * t + c] : 0.0;
                        for (int b = 0; b < kEqBands; ++b) v = eq[(size_t) j][(size_t) c][(size_t) b].run (v);
                        for (int k = 0; k < kStems; ++k) if (dipOn[(size_t) k] && k != j && plan.roomDb[(size_t) j] <= 1e-4) v = dip[(size_t) j][(size_t) c][(size_t) k].run (v);
                        y[2 * (i0 + i) + c] = (float) v; } } }
        }
    }
private:
    static constexpr int kSub = 32;
    void updateDips (long at)
    {
        for (int k = 0; k < kStems; ++k)
        {   dipOn[(size_t) k] = plan.roomDb[(size_t) k] > 1e-4 && an != nullptr;
            if (! dipOn[(size_t) k]) continue;
            const auto& act = an->p[(size_t) k].act; float a = 0;
            if (! act.empty() && at >= 0)
            {   const double hp = (double) at / kHop; const long h = (long) hp; const double f = hp - (double) h;
                const float a0 = act[(size_t) std::min ((long) act.size() - 1, h)], a1 = act[(size_t) std::min ((long) act.size() - 1, h + 1)];
                a = (float) (a0 + f * (a1 - a0)); }
            const Coefs co = peak (sr, kHomeHz[plan.home[(size_t) k]], 1.1, -plan.roomDb[(size_t) k] * a);
            for (int j = 0; j < kStems; ++j) for (int c = 0; c < 2; ++c) dip[(size_t) j][(size_t) c][(size_t) k].k = co; }
    }
    double sr = 44100; Plan plan; const Analysis* an = nullptr;
    std::array<std::array<std::array<Biquad, kEqBands>, 2>, kStems> eq {};
    std::array<std::array<std::array<Biquad, kStems>, 2>, kStems> dip {};
    std::array<bool, kStems> dipOn {};
};

// ---------------------------------------------------------------- the user's own EQ, per stem
// Five bands per stem: a low shelf, three bells, a high shelf. On top of everything DECANT decides (the gentle EQ
// toward the reference stays as it is); it is not measured into the balance. Changes glide over about 20 ms.
static constexpr int kUserBands = 5;
static constexpr double kUserHz[kUserBands] = { 80, 250, 1000, 4000, 10000 };
struct UserBand { double hz = 1000, db = 0, q = 0.9; };
struct UserEq
{
    bool on = true;
    std::array<UserBand, kUserBands> band { { { kUserHz[0] }, { kUserHz[1] }, { kUserHz[2] }, { kUserHz[3] }, { kUserHz[4] } } };
    bool flat() const { if (! on) return true; for (const auto& b : band) if (std::abs (b.db) > 1e-4) return false; return true; }
};
inline Coefs userCoefs (double sr, int b, const UserBand& u)
{
    return b == 0 ? shelf (sr, u.hz, u.db, false) : b == kUserBands - 1 ? shelf (sr, u.hz, u.db, true) : peak (sr, u.hz, u.q, u.db);
}
// the level change of one filter at hz (dB)
inline double responseDb (const Coefs& k, double sr, double hz)
{
    const double w = 2 * kPi * hz / sr; const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
    return 20 * std::log10 (std::abs ((k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2)) + 1e-20);
}
inline double userResponseDb (const UserEq& e, double hz, double sr = 96000)
{
    if (! e.on) return 0; double d = 0;
    for (int b = 0; b < kUserBands; ++b) if (std::abs (e.band[(size_t) b].db) > 1e-4) d += responseDb (userCoefs (sr, b, e.band[(size_t) b]), sr, hz);
    return d;
}
// the gentle EQ toward the reference (a plan's eqDb), the same way
inline double autoResponseDb (const std::array<double, kEqBands>& eqDb, double hz, double sr = 96000)
{
    double d = 0;
    for (int b = 0; b < kEqBands; ++b) if (std::abs (eqDb[(size_t) b]) > 1e-4)
        d += responseDb (b == 0 ? shelf (sr, kEqHz[0], eqDb[0], false) : b == kEqBands - 1 ? shelf (sr, kEqHz[b], eqDb[(size_t) b], true) : peak (sr, kEqHz[b], 0.9, eqDb[(size_t) b]), sr, hz);
    return d;
}

class StemEq
{
public:
    void prepare (double rate) { sr = rate; for (auto& s : st) { s.cur = s.want = UserEq(); s.cur.on = true; s.live = false; for (auto& c : s.f) for (auto& f : c) f.clear(); } }
    void set (int k, const UserEq& e) { st[(size_t) k].want = e; }
    // one stem's left and right samples (n of them, `step` apart), changed in place
    void process (int k, float* L, float* R, int n, int step)
    {
        auto& s = st[(size_t) k];
        UserEq goal = s.want; if (! goal.on) for (auto& b : goal.band) b.db = 0;      // off: glide to flat
        goal.on = true;
        bool goalFlat = true; for (const auto& b : goal.band) goalFlat &= std::abs (b.db) < 1e-4;
        if (goalFlat && ! s.live) { s.cur = goal; return; }                           // flat and settled: untouched, exactly
        const double a = 1.0 - std::exp (-(double) kSub / (0.02 * sr));
        for (int i0 = 0; i0 < n; i0 += kSub)
        {
            const int m = std::min (kSub, n - i0);
            bool moved = ! s.live, settled = true;
            for (int b = 0; b < kUserBands; ++b)
            {   auto& c = s.cur.band[(size_t) b]; const auto& g = goal.band[(size_t) b];
                const double d0 = c.db, h0 = c.hz, q0 = c.q;
                c.db += a * (g.db - c.db); c.hz = std::exp (std::log (c.hz) + a * (std::log (g.hz) - std::log (c.hz))); c.q = std::exp (std::log (c.q) + a * (std::log (g.q) - std::log (c.q)));
                if (std::abs (c.db - g.db) < 1e-3 && std::abs (c.hz / g.hz - 1) < 1e-4 && std::abs (c.q / g.q - 1) < 1e-4) c = g; else settled = false;
                moved |= c.db != d0 || c.hz != h0 || c.q != q0; }
            if (moved) for (int b = 0; b < kUserBands; ++b) s.f[0][(size_t) b].k = s.f[1][(size_t) b].k = userCoefs (sr, b, s.cur.band[(size_t) b]);
            s.live = true;
            for (int i = i0; i < i0 + m; ++i)
            {   double l = L[(size_t) i * (size_t) step], r = R[(size_t) i * (size_t) step];
                for (int b = 0; b < kUserBands; ++b) { l = s.f[0][(size_t) b].run (l); r = s.f[1][(size_t) b].run (r); }
                L[(size_t) i * (size_t) step] = (float) l; R[(size_t) i * (size_t) step] = (float) r; }
            if (settled && goalFlat) { s.live = false; for (auto& c : s.f) for (auto& f : c) f.clear(); return; }   // back to flat: drop out
        }
    }
private:
    static constexpr int kSub = 32;
    struct One { UserEq cur, want; bool live = false; std::array<std::array<Biquad, kUserBands>, 2> f {}; };
    double sr = 44100; std::array<One, kStems> st {};
};

// ---------------------------------------------------------------- deciding the plan
// How well stem k is heard where it lives: its level against the other three, in its home band, only while it plays
// (dB). A plain lift of x dB raises this by x; the others dipping there by d raises it by about d. That is the
// yardstick that tells how much of a stem's lift the room already gave it.
struct Heard
{
    Biquad me, rest, me2, rest2; double em = 1e-20, er = 1e-20; long t = 0; int k = 0; const std::vector<float>* act = nullptr;
    void begin (double sr, int stem, const Analysis& an)
    {   k = stem; act = &an.p[(size_t) k].act; t = 0; em = er = 1e-20;
        me.k = rest.k = me2.k = rest2.k = bandpass (sr, kHomeHz[an.p[(size_t) k].home], 1.4); }        // 4th order: the band, not its skirts
    void push (const std::array<const float*, kStems>& st, long n, const double* g)
    {   for (long i = 0; i < n; ++i, ++t)
        {   double vm = 0, vr = 0;
            for (int j = 0; j < kStems; ++j) { const double v = g[j] * 0.5 * (st[(size_t) j][2 * i] + st[(size_t) j][2 * i + 1]); (j == k ? vm : vr) += v; }
            const double ym = me2.run (me.run (vm)), yr = rest2.run (rest.run (vr));
            const long h = t / kHop; if (h < (long) act->size() && (*act)[(size_t) h] > 0.5f) { em += ym * ym; er += yr * yr; } } }
    double db() const { return 10 * std::log10 (em / er); }
};

// By section: each section aimed at the target on its own (STYLE: its own stems into the style's ranges; MANUAL: its own
// balance; REFERENCE: the reference's), its gains kept within sectionLimitDb of the whole song's, a stem that is barely
// there in a section left at the song's gain, and each section as loud as the whole-song plan leaves it. `levels`: the
// loudness record the gains act on (the shaped stems when the room or EQ shape them).
inline void addSections (Plan& p, const Analysis& an, const Measure& levels, const Balance& target, const Settings& st, const std::array<double, kStems>& first)
{
    p.sections.clear();
    std::vector<long> starts { 0 };                                // where each section starts (song frames)
    if (! st.userStarts.empty()) { for (long f : st.userStarts) if (f > 0 && f < (long) an.m.frames * an.m.block) starts.push_back (f); }
    else for (size_t i = 1; i < an.sections.size(); ++i) starts.push_back ((long) an.sections[i] * an.m.block);
    if (! st.bySection || starts.size() < 2) return;
    double gSong[kStems]; for (int k = 0; k < kStems; ++k) gSong[k] = dbToGain (p.gainDb[(size_t) k] + p.levelDb);
    auto blockOf = [&] (long f) { return std::clamp ((int) std::lround ((double) f / an.m.block), 0, an.m.frames); };
    for (size_t i = 0; i < starts.size(); ++i)
    {
        const int a = std::min (blockOf (starts[i]), an.m.frames - 1), b = std::max (a + 1, i + 1 < starts.size() ? blockOf (starts[i + 1]) : an.m.frames);
        const Measure raw = partOf (an.m, a, b), shaped = partOf (levels, a, b);
        const Balance now = balanceOf (raw);
        const Balance aim = st.style >= 0 ? styleTarget (now, st.style) : st.targetIsSong ? now : target;
        const Settings::Copy mine = i < st.copies.size() ? st.copies[i] : Settings::Copy();
        const double amount = mine.amount >= 0 ? mine.amount : st.amount, range = mine.rangeDb >= 0 ? mine.rangeDb : st.rangeDb;
        const double limit = mine.own() ? 2 * std::max (range, st.rangeDb) : st.sectionLimitDb;   // (set by hand: only its own RANGE holds it)
        Balance want; for (int k = 0; k < kStems; ++k) want.rel[k] = now.rel[k] + amount * (aim.rel[k] - now.rel[k]) + st.trimDb[(size_t) k];
        const auto plain = solveGains (raw, want, range);
        Plan::Section sec; sec.start = starts[i]; sec.now = now; sec.amount = amount; sec.rangeDb = range; sec.own = mine.own();
        const std::array<double, kStems> own = mine.trimDb;
        double g[kStems];
        for (int k = 0; k < kStems; ++k)
        {   const double d = now.rel[k] < -30.0 ? 0.0 : std::clamp (plain[(size_t) k] - first[(size_t) k], -limit, limit);
            sec.gainDb[(size_t) k] = p.gainDb[(size_t) k] + d + own[(size_t) k];   // the section's own trims straight on top (not held to the limit)
            sec.target.rel[k] = want.rel[k] + own[(size_t) k]; sec.trimUsed[(size_t) k] = own[(size_t) k];
            g[k] = dbToGain (sec.gainDb[(size_t) k] + p.levelDb); }
        sec.levelDb = p.levelDb + std::clamp (shaped.levels (gSong).mix - shaped.levels (g).mix, -limit, limit);
        if (i < st.copies.size() && st.copies[i].set) { sec.gainDb = st.copies[i].gainDb; sec.levelDb = st.copies[i].levelDb; sec.copied = true; }   // given another's by hand
        for (int k = 0; k < kStems; ++k) sec.heardDb[(size_t) k] = sec.gainDb[(size_t) k] + p.roomGotDb[(size_t) k];
        p.sections.push_back (sec);
    }
}

// target: the balance wanted (from a reference song, or the song's own balance for MANUAL); refEq: the reference
// stems' tonal balance for the gentle EQ (nullptr: no EQ). Runs the shaping over the whole song to measure what the
// dips and EQ really do, so what is shown is what will be heard.
inline Plan decide (const Song& s, const Analysis& an, const Balance& target, const Settings& st, const std::array<std::array<double, kEqBands>, kStems>* refEq)
{
    Plan p; p.trimUsed = st.trimDb;
    for (int k = 0; k < kStems; ++k) p.home[(size_t) k] = an.p[(size_t) k].home;
    for (int k = 0; k < kStems; ++k) p.target.rel[k] = an.now.rel[k] + st.amount * (target.rel[k] - an.now.rel[k]) + st.trimDb[(size_t) k];
    const auto first = solveGains (an.m, p.target, st.rangeDb);    // the plain answer: gains only
    p.gainDb = first;

    if (st.gentleEq && refEq != nullptr && st.amount > 0)
        for (int k = 0; k < kStems; ++k) for (int b = 0; b < kEqBands; ++b)
            p.eqDb[(size_t) k][(size_t) b] = std::clamp (0.5 * st.amount * ((*refEq)[(size_t) k][(size_t) b] - an.p[(size_t) k].eqShareDb[(size_t) b]), -st.eqLimitDb, st.eqLimitDb);
    // the lift each stem needs against the others (the loudness-keeping shift moves all four alike, so take it out)
    double mean = 0; for (double g : first) mean += g / kStems;
    std::array<double, kStems> lift {};
    for (int k = 0; k < kStems; ++k) lift[(size_t) k] = first[(size_t) k] - *std::min_element (first.begin(), first.end()) > 0.25 ? first[(size_t) k] - mean : 0.0;
    if (st.makeRoom)
        for (int k = 0; k < kStems; ++k) if (lift[(size_t) k] > 0.25) p.roomDb[(size_t) k] = std::min (lift[(size_t) k], st.roomLimitDb);

    const double one[kStems] = { 1, 1, 1, 1 };
    if (! p.any()) { p.after = an.now; addSections (p, an, an.m, target, st, first); return p; }
    bool shaping = false; for (int k = 0; k < kStems; ++k) { if (p.roomDb[(size_t) k] > 0) shaping = true; for (double e : p.eqDb[(size_t) k]) if (std::abs (e) > 1e-9) shaping = true; }
    if (! shaping)
    {   double g[kStems]; for (int k = 0; k < kStems; ++k) g[k] = dbToGain (p.gainDb[(size_t) k]);
        p.after = balanceOf (an.m, g);
        for (int k = 0; k < kStems; ++k) { if (p.gainDb[(size_t) k] > 0) p.boostTotal += p.gainDb[(size_t) k]; else p.cutTotal -= p.gainDb[(size_t) k]; }
        p.heardDb = p.gainDb; addSections (p, an, an.m, target, st, first); return p; }

    // the shaped stems, as they will be heard: measured piece by piece (never all held at once)
    double g[kStems]; for (int k = 0; k < kStems; ++k) g[k] = dbToGain (first[(size_t) k]);
    Renderer r; r.prepare (s.sr); r.setPlan (p, &an);
    Measure m2; m2.begin (s.sr);
    std::array<Heard, kStems> hRaw, hShp;
    for (int k = 0; k < kStems; ++k) if (p.roomDb[(size_t) k] > 0) { hRaw[(size_t) k].begin (s.sr, k, an); hShp[(size_t) k].begin (s.sr, k, an); }
    const long chunk = 4096; std::array<std::vector<float>, kStems> buf; for (auto& v : buf) v.resize ((size_t) (2 * chunk));
    std::vector<float> mixBuf ((size_t) (2 * chunk));
    for (long pos = 0; pos < s.n; pos += chunk)
    {   const int m = (int) std::min (chunk, s.n - pos);
        r.shape (s, pos, m, { buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data() });
        for (long i = 0; i < 2 * m; ++i)
        {   double v = s.mix[(size_t) (2 * pos + i)]; for (int k = 0; k < kStems; ++k) v += buf[(size_t) k][(size_t) i] - s.stem[(size_t) k][(size_t) (2 * pos + i)];
            mixBuf[(size_t) i] = (float) v; }
        const std::array<const float*, kStems> raw { s.stem[0].data() + 2 * pos, s.stem[1].data() + 2 * pos, s.stem[2].data() + 2 * pos, s.stem[3].data() + 2 * pos },
                                               shp { buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data() };
        m2.push (mixBuf.data(), shp, m);
        for (int k = 0; k < kStems; ++k) if (p.roomDb[(size_t) k] > 0) { hRaw[(size_t) k].push (raw, m, g); hShp[(size_t) k].push (shp, m, g); } }
    m2.finish();

    // how much of each lift the room already gave: heard in its band, shaped against plain, at the plain gains
    for (int k = 0; k < kStems; ++k)
        if (p.roomDb[(size_t) k] > 0)
        {   const double credit = std::clamp (hShp[(size_t) k].db() - hRaw[(size_t) k].db(), 0.0, lift[(size_t) k]);
            p.roomGotDb[(size_t) k] = credit; p.gainDb[(size_t) k] = first[(size_t) k] - credit; }
    // keep the song as loud as it was
    for (int k = 0; k < kStems; ++k) g[k] = dbToGain (p.gainDb[(size_t) k]);
    p.levelDb = std::clamp (an.m.levels (one).mix - m2.levels (g).mix, -st.rangeDb, st.rangeDb);
    for (int k = 0; k < kStems; ++k) g[k] = dbToGain (p.gainDb[(size_t) k] + p.levelDb);
    p.after = balanceOf (m2, g);
    for (int k = 0; k < kStems; ++k)
    {   p.heardDb[(size_t) k] = p.gainDb[(size_t) k] + p.roomGotDb[(size_t) k];  // against the others; levelDb moves all alike
        p.roomTotal += p.roomGotDb[(size_t) k];
        if (p.gainDb[(size_t) k] > 0) p.boostTotal += p.gainDb[(size_t) k]; else p.cutTotal -= p.gainDb[(size_t) k]; }
    addSections (p, an, m2, target, st, first);
    return p;
}
inline double stemGain (const Plan& p, int k) { return dbToGain (p.gainDb[(size_t) k] + p.levelDb); }

// The gain of stem k at song frame `at`: by section. A section's settings hold up to its end; the next one's come in
// right after the line is crossed, over a tenth of a second (no click)
inline double stemGainAt (const Plan& p, int k, long at, double sr)
{
    if (p.sections.size() < 2) return stemGain (p, k);
    size_t i = 0; while (i + 1 < p.sections.size() && p.sections[i + 1].start <= at) ++i;
    auto dbOf = [&] (size_t j) { return p.sections[j].gainDb[(size_t) k] + p.sections[j].levelDb; };
    double db = dbOf (i); const double in = (double) (at - p.sections[i].start) / (0.1 * sr);
    if (i > 0 && in < 1.0) db = dbOf (i - 1) + (db - dbOf (i - 1)) * in;
    return dbToGain (db);
}

// The reference's stem tonal balance, for the gentle EQ
inline std::array<std::array<double, kEqBands>, kStems> tonalBalance (const Analysis& a)
{
    std::array<std::array<double, kEqBands>, kStems> t {};
    for (int k = 0; k < kStems; ++k) t[(size_t) k] = a.p[(size_t) k].eqShareDb;
    return t;
}
}
