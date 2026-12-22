// VERDICT, the balance stage: a broad, slow equaliser that follows the verdicts on the song's tone and, if asked, eases
// what dominates and lifts what is buried while the song plays. No JUCE in here.
//
// EASE and LIFT measure each band against what the bands carry on average (by energy; the bands are equally wide to the
// ear, so a pink-like sound is left alone). Their amounts were set by measuring a well-liked dynamic equaliser on one
// finished mix (how far it moved each band at moderate settings), not by copying how it works. One song: a starting point.
//
// The same promises as the cuts:
//   - No latency and nothing before its cause: eighteen minimum-phase bells half an octave apart, in series.
//   - With nothing to do the sound is not touched at all (bit for bit).
//   - The low end is kept: below 150 Hz nothing moves unless KEEP LOW END is switched off, and then 1.5 dB at most.
//   - It is slow. A band's gain takes at least 50 ms, and at least eight of its own periods, to get anywhere, so the
//     movement itself adds no tones beside a bass note. A move that belongs to a part of the song fades over a second.
//   - Small. 4 dB at most in a band, whatever is asked.
//   - Left and right always get the same gains (they are worked out on the mono sum).
// What it shows is what it does: the gains the window draws are the ones the bells are set to.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace verdict
{
constexpr int kBalBands = 18, kMaxMoves = 12, kMoveParts = 16;
constexpr double kBalQ = 2.2, kBalLowHz = 150.0, kBalMaxDb = 4.0, kBalMaxLowDb = 1.5;
constexpr double kEaseDown = 0.09, kEaseUp = 1.55, kLiftUp = 1.5, kLiftTop = 0.6;      // EASE: dB down for each dB over; the most it brings up what is under; LIFT: the most it brings up
inline double balHz (int b) { return 40.0 * std::pow (2.0, b * 0.5); }                      // 40 Hz .. 14.5 kHz

// what one bell does at f (dB), as the filter below makes it (the frequency axis bent the way the filter bends it)
inline double bellDb (double f, double f0, double gainDb, double sr, double q = kBalQ)
{
    if (std::abs (gainDb) < 1e-6) return 0.0;
    const double pi = 3.14159265358979323846, A = std::pow (10.0, gainDb / 40.0), w = std::tan (pi * std::min (f, sr * 0.49) / sr) / std::tan (pi * std::min (f0, sr * 0.49) / sr);
    const double re = 1.0 - w * w, n = re * re + (w * A / q) * (w * A / q), d = re * re + (w / (A * q)) * (w / (A * q));
    return 10.0 * std::log10 (std::max (1e-20, n) / std::max (1e-20, d));
}

// one verdict on the tone, as the audio thread needs it
struct MoveSpec
{
    bool on = false, whole = true;              // whole: it holds for (nearly) all of the song, so it also holds when the host gives no position
    float hz = 1000.0f, widthOct = 1.0f, gainDb = 0.0f;
    int parts = 0; float from[kMoveParts] {}, to[kMoveParts] {};
};
struct MoveSet { MoveSpec m[kMaxMoves]; };

class Balancer
{
public:
    // the controls (any thread)
    std::atomic<bool> on { true }, keepLow { true };
    std::atomic<float> amount { 1.0f }, ease { 0.0f }, lift { 0.0f }, tilt { 0.0f };      // amount 0..1.5, ease and lift 0..1, tilt -1..1
    // what the window shows (written by the audio thread): each bell's gain; of that, what the verdicts ask and what the live part asks (dB at the band)
    struct Meters { std::atomic<float> gainDb[kBalBands], verdictDb[kBalBands], liveDb[kBalBands]; std::atomic<float> holdDb { 0 }; } meters;      // holdDb: the one gain that keeps the level where it was

    void prepare (double sampleRate)
    {
        sr = sampleRate; const double pi = 3.14159265358979323846;
        for (int b = 0; b < kBalBands; ++b)
        {
            Band& q = bd[b]; q = Band(); q.hz = std::min (balHz (b), sr * 0.45); q.g = std::tan (pi * q.hz / sr); q.kMove = 1.0 - std::exp (-1.0 / (std::max (0.05, 8.0 / q.hz) * sr));
            q.kDet = 1.0 - std::exp (-1.0 / (std::max (0.08, 6.0 / q.hz) * sr)); q.dg = q.g; q.dk = 1.0 / kBalQ; q.da1 = 1.0 / (1.0 + q.dg * (q.dg + q.dk)); q.da2 = q.dg * q.da1; q.da3 = q.dg * q.da2;
            setBell (q, 0.0); meters.gainDb[b].store (0); meters.verdictDb[b].store (0); meters.liveDb[b].store (0);
        }
        // the trend across the bands: a straight line fitted around each band (1.5 octaves either side counts most)
        for (int b = 0; b < kBalBands; ++b)
        {
            double s0 = 0, s1 = 0, s2 = 0, w[kBalBands]; for (int j = 0; j < kBalBands; ++j) { const double d = j - b; w[j] = std::exp (-0.5 * (d / 3.0) * (d / 3.0)); s0 += w[j]; s1 += w[j] * d; s2 += w[j] * d * d; }
            const double det = s0 * s2 - s1 * s1; for (int j = 0; j < kBalBands; ++j) trendW[b][j] = w[j] * (s2 - s1 * (j - b)) / det;
        }
        // from "this many dB at each band" to the bells' gains: the bells overlap, so the wish is un-mixed (gently: a rough wish stays rough-free)
        {
            double M[kBalBands][kBalBands], A[kBalBands][2 * kBalBands];
            for (int i = 0; i < kBalBands; ++i) for (int j = 0; j < kBalBands; ++j) M[i][j] = bellDb (bd[i].hz, bd[j].hz, 1.0, sr);
            for (int i = 0; i < kBalBands; ++i) for (int j = 0; j < kBalBands; ++j) { double s = 0; for (int k = 0; k < kBalBands; ++k) s += M[k][i] * M[k][j]; A[i][j] = s + (i == j ? 0.02 : 0.0); A[i][kBalBands + j] = M[j][i]; }
            for (int c = 0; c < kBalBands; ++c)
            {
                int p = c; for (int r = c + 1; r < kBalBands; ++r) if (std::abs (A[r][c]) > std::abs (A[p][c])) p = r;
                if (p != c) for (int k = 0; k < 2 * kBalBands; ++k) std::swap (A[c][k], A[p][k]);
                const double d = A[c][c]; for (int k = 0; k < 2 * kBalBands; ++k) A[c][k] /= d;
                for (int r = 0; r < kBalBands; ++r) if (r != c) { const double f = A[r][c]; if (f != 0) for (int k = 0; k < 2 * kBalBands; ++k) A[r][k] -= f * A[c][k]; }
            }
            for (int i = 0; i < kBalBands; ++i) for (int j = 0; j < kBalBands; ++j) unmix[i][j] = A[i][kBalBands + j];
        }
        for (auto& g : gate) g = 0; holdTarget = holdDb = 0; hold = 1; running = false; detOn = false; warm = 0; kSlow = 0; dt = 0;
    }
    void setMoves (const MoveSet& s) { moves = s; anyMove = false; for (auto& m : moves.m) anyMove = anyMove || (m.on && std::abs (m.gainDb) > 0.01f); }

    // is there anything it is asked to do?
    bool wanted() const
    {
        if (! on.load (std::memory_order_relaxed)) return false;
        return (anyMove && amount.load (std::memory_order_relaxed) > 0.001f) || ease.load (std::memory_order_relaxed) > 0.001f || lift.load (std::memory_order_relaxed) > 0.001f || std::abs (tilt.load (std::memory_order_relaxed)) > 0.001f;
    }
    bool active() const { return running; }      // still working (also while it fades out)

    // once per control step (seconds since the last one; the song position or -1)
    void control (double stepSeconds, double pos)
    {
        const bool want = wanted();
        if (want && ! running) { for (auto& q : bd) { q.l1 = q.l2 = q.r1 = q.r2 = 0; q.now = 0; setBell (q, 0.0); } running = true; }
        if (! running) return;
        if (dt != stepSeconds) { dt = stepSeconds; kSlow = 1.0 - std::exp (-stepSeconds / 6.0); }
        const double amt = want ? std::clamp ((double) amount.load (std::memory_order_relaxed), 0.0, 1.5) : 0.0, es = want ? std::clamp ((double) ease.load (std::memory_order_relaxed), 0.0, 1.0) : 0.0,
                     li = want ? std::clamp ((double) lift.load (std::memory_order_relaxed), 0.0, 1.0) : 0.0, ti = want ? std::clamp ((double) tilt.load (std::memory_order_relaxed), -1.0, 1.0) : 0.0;
        const bool low = keepLow.load (std::memory_order_relaxed);
        double verdictPart[kBalBands] {}, livePart[kBalBands] {}, wish[kBalBands];
        // the verdicts: each in its parts of the song, fading over a second
        for (int i = 0; i < kMaxMoves; ++i)
        {
            const MoveSpec& m = moves.m[i]; double target = 0;
            if (m.on && amt > 0) { if (pos < 0 || m.parts == 0) target = m.whole ? 1.0 : 0.0; else for (int k = 0; k < m.parts; ++k) if (pos >= m.from[k] && pos < m.to[k]) { target = 1.0; break; } }
            gate[i] += std::clamp (target - gate[i], -stepSeconds, stepSeconds);
            if (gate[i] < 1e-6) continue;
            const double sg = std::max (0.35, 0.5 * (double) m.widthOct);
            for (int b = 0; b < kBalBands; ++b) { const double o = std::log2 (bd[b].hz / (double) m.hz) / sg; verdictPart[b] += gate[i] * amt * m.gainDb * std::exp (-0.5 * o * o); }
        }
        // the live part: each band against the line through its neighbours, and against what is usual for this song
        const bool det = es > 0 || li > 0; if (det && ! detOn) { warm = 0; for (auto& q : bd) { q.e = 0; q.d1 = q.d2 = 0; q.base = 0; } } detOn = det;
        if (det)
        {
            double lv[kBalBands], tot = 0;
            for (int b = 0; b < kBalBands; ++b) { lv[b] = 10.0 * std::log10 (bd[b].e + 1e-14); tot += bd[b].e; }
            // what a band is measured against: what the bands carry on average, by energy. The bands are equally wide to the ear,
            // so an even, pink-like sound has every band on that mark and is left alone; in a mix the heavy bands set it.
            const double mean = 10.0 * std::log10 (tot / kBalBands + 1e-14); warm += stepSeconds; const bool sounding = tot > 1e-7;      // (about -70 dBFS in all)
            double eIn = 0, eOut = 0;
            for (int b = 0; b < kBalBands; ++b)
            {
                Band& q = bd[b]; double tr = 0; for (int j = 0; j < kBalBands; ++j) tr += trendW[b][j] * lv[j]; const double dev = lv[b] - tr;
                if (warm < 0.5) { q.base = dev; continue; }
                if (! sounding) continue;
                q.base += kSlow * (dev - q.base);
                const double over = std::clamp (lv[b] - mean, -40.0, 24.0), under = std::max (0.0, -over), heard = std::clamp ((lv[b] - (mean - 45.0)) / 10.0, 0.0, 1.0);      // heard: nothing is raised out of silence
                // EASE 1: a band over the mark is turned down; the bands under it come up, by up to 1.5 dB. In a bass-heavy mix that opens everything above the bass.
                const double even = over > 0 ? -kEaseDown * over : kEaseUp * std::tanh (under / 9.0) * heard;
                // EASE 2: a lump that stands out of the line through its neighbours is turned down. Below 3 kHz only, fading out by 6 kHz: the top end is not held back.
                const double lump = std::clamp (dev - 0.3 * q.base - 0.5, 0.0, 4.0) * 0.5 * std::clamp (1.0 - std::log2 (q.hz / 3000.0), 0.0, 1.0);
                // LIFT: brings up what is under the mark, most where the ear is most awake (around 3 kHz), a little over half as much at the very top, less towards the low mids
                const double o = std::log2 (q.hz / 3000.0), where = o >= 0 ? std::max (kLiftTop, std::exp (-0.5 * (o / 1.1) * (o / 1.1))) : std::exp (-0.5 * (o / 1.4) * (o / 1.4));
                livePart[b] = std::clamp (es * (even - lump) + li * kLiftUp * where * std::tanh (under / 8.0) * heard, -3.0, 3.0);
                const double used = q.hz < kBalLowHz ? (low ? 0.0 : std::clamp (livePart[b], -kBalMaxLowDb, kBalMaxLowDb)) : livePart[b]; eIn += q.e; eOut += q.e * std::pow (10.0, used / 10.0);
            }
            // the level is held: what EASE and LIFT add in all is taken off the whole (one gain for everything, so nothing is equalised by it)
            holdTarget = eIn > 1e-12 && warm >= 0.5 ? std::clamp (-10.0 * std::log10 (eOut / eIn), -2.0, 1.0) : 0.0;
        }
        else holdTarget = 0.0;
        { holdDb += (1.0 - std::exp (-stepSeconds / 0.4)) * (holdTarget - holdDb); if (std::abs (holdDb) < 1e-4 && holdTarget == 0.0) holdDb = 0.0; hold = holdDb == 0.0 ? 1.0 : std::pow (10.0, holdDb / 20.0); meters.holdDb.store ((float) holdDb, std::memory_order_relaxed); }
        for (int b = 0; b < kBalBands; ++b)
        {
            const double hz = bd[b].hz; double w = verdictPart[b] + livePart[b] + ti * 0.6 * std::log2 (hz / 1000.0);
            if (hz < kBalLowHz) w = low ? 0.0 : std::clamp (w, -kBalMaxLowDb, kBalMaxLowDb); else if (low && hz < kBalLowHz * 1.5) w *= 0.5;
            wish[b] = std::clamp (w, -kBalMaxDb, kBalMaxDb);
            meters.verdictDb[b].store ((float) verdictPart[b], std::memory_order_relaxed); meters.liveDb[b].store ((float) livePart[b], std::memory_order_relaxed);
        }
        bool any = want; const double k = stepSeconds * sr;
        for (int b = 0; b < kBalBands; ++b)
        {
            Band& q = bd[b]; double g = 0; for (int j = 0; j < kBalBands; ++j) g += unmix[b][j] * wish[j];
            g = std::clamp (g, -kBalMaxDb * 1.25, kBalMaxDb * 1.25); if (bd[b].hz < kBalLowHz) g = low ? 0.0 : std::clamp (g, -kBalMaxLowDb, kBalMaxLowDb);
            const double next = q.now + (1.0 - std::pow (1.0 - q.kMove, k)) * (g - q.now), set = std::abs (next) < 1e-4 && g == 0.0 ? 0.0 : next;
            if (set != q.now) { q.now = set; setBell (q, set); }
            any = any || q.now != 0.0; meters.gainDb[b].store ((float) q.now, std::memory_order_relaxed);
        }
        if (! any && holdDb == 0.0) running = false;
    }
    // every sample: what the bands hold (for the live part), from the sound as it came in
    inline void feed (double xm)
    {
        if (! detOn) return;
        for (auto& q : bd) { const double v3 = xm - q.d2, v1 = q.da1 * q.d1 + q.da2 * v3, v2 = q.d2 + q.da2 * q.d1 + q.da3 * v3; q.d1 = 2.0 * v1 - q.d1; q.d2 = 2.0 * v2 - q.d2; const double y = q.dk * v1; q.e += q.kDet * (y * y - q.e); }
    }
    // every sample: the bells
    inline void apply (double& l, double& r)
    {
        if (hold != 1.0) { l *= hold; r *= hold; }
        for (auto& q : bd)
        {
            if (q.now == 0.0) continue;      // (asleep)
            { const double v3 = l - q.l2, v1 = q.a1 * q.l1 + q.a2 * v3, v2 = q.l2 + q.a2 * q.l1 + q.a3 * v3; q.l1 = 2.0 * v1 - q.l1; q.l2 = 2.0 * v2 - q.l2; l += q.m1 * v1; }
            { const double v3 = r - q.r2, v1 = q.a1 * q.r1 + q.a2 * v3, v2 = q.r2 + q.a2 * q.r1 + q.a3 * v3; q.r1 = 2.0 * v1 - q.r1; q.r2 = 2.0 * v2 - q.r2; r += q.m1 * v1; }
        }
    }
    double bandHz (int b) const { return bd[std::clamp (b, 0, kBalBands - 1)].hz; }

private:
    struct Band
    {
        double hz = 1000, g = 0, a1 = 0, a2 = 0, a3 = 0, m1 = 0, l1 = 0, l2 = 0, r1 = 0, r2 = 0, now = 0, kMove = 0;      // the bell
        double dg = 0, dk = 0, da1 = 0, da2 = 0, da3 = 0, d1 = 0, d2 = 0, e = 0, kDet = 0, base = 0;                      // the band's own level
    };
    static void setBell (Band& q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), k = 1.0 / (kBalQ * A); q.a1 = 1.0 / (1.0 + q.g * (q.g + k)); q.a2 = q.g * q.a1; q.a3 = q.g * q.a2; q.m1 = k * (A * A - 1.0);
        if (db == 0.0) { q.m1 = 0; q.l1 = q.l2 = q.r1 = q.r2 = 0; }      // asleep: woken with a clean slate
    }
    double sr = 48000, dt = 0, kSlow = 0, warm = 0, holdTarget = 0, holdDb = 0, hold = 1; Band bd[kBalBands]; MoveSet moves; bool anyMove = false, running = false, detOn = false;
    double gate[kMaxMoves] {}, trendW[kBalBands][kBalBands] {}, unmix[kBalBands][kBalBands] {};
};
}
