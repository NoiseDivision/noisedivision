// VERDICT's cutting engine. Plain C++ (no JUCE), no allocation after prepare(), no look-ahead, latency 0.
//
// The rules it is built to (see TESTING.md for the measurements):
//   * Minimum phase only. Nothing is ever delayed to look ahead, so nothing can sound before a hit (no pre-ringing).
//   * A cut is  out = in - (1 - G) * band(in),  the band being one fixed two-pole band-pass (a trapezoidal state-variable
//     filter, which stays stable while its settings move). G is the only thing that moves. With G = 1 the output IS the
//     input, to the bit: a cut that is not acting does nothing at all, not even a phase shift.
//   * A cut never boosts (G <= 1) and there is no make-up gain.
//   * Peak guard: taking a band away shifts phases a little, and that alone can lift a sample peak by a few tenths of a
//     dB. The engine remembers the loudest peak of what came in and of what would go out, and turns the whole output
//     down by their ratio: one small, steady trim that comes in over 20 ms and is kept with the project. If the
//     input's own peak later catches up, the trim eases back over a second. Not a limiter: the waveform is never
//     reshaped and nothing is delayed. The very
//     first peak of its kind passes as it is (the guard cannot know it before it has happened); from then on the
//     output's peak is no higher than the input's.
//   * How fast G may move is tied to the cut's own frequency (never faster than a few periods), so a working cut does not
//     grow sidebands on bass.
//   * Below 150 Hz cuts are wider (Q at most 8) and shallower (4 dB at most, 6 dB for all of them together), and the same
//     gain goes to left and right everywhere, so the low end keeps its timing, its level and its mono sum.
//   * "When it rings": a cut opens only while its band stands above its neighbours (two bands half an octave either
//     side). No threshold to set, and loud bass cannot open a cut in the highs.
//   * "Tail only": the cut is held closed while a hit passes, then opens on what rings on after it.
//   * Each cut knows the parts of the song it belongs to and stays closed outside them.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace verdict
{
static constexpr int kMaxCuts = 16, kMaxParts = 16;
static constexpr double kLowHz = 150.0;

struct CutSpec
{
    bool on = false; double freq = 1000.0; float q = 20.0f, depthDb = 6.0f;      // depth: the most it may take away (positive dB)
    int mode = 0;                                                                // 0 when it rings, 1 tail only, 2 always
    bool follow = false;                                                         // let the centre ride the tone (120 cents either way)
    int parts = 0; float from[kMaxParts] = {}, to[kMaxParts] = {};               // where in the song (seconds); none = everywhere
};
struct CutSet { CutSpec c[kMaxCuts]; };

// The widest and deepest a cut may be at a frequency (the user can make it shallower, never deeper or narrower than this).
inline float maxQAt (double hz) { return hz < kLowHz ? 8.0f : hz < 1000.0 ? 30.0f : hz < 4000.0 ? 60.0f : 150.0f; }
inline float maxDepthAt (double hz) { return hz < kLowHz ? 4.0f : 12.0f; }

}
#include "VerdictBalance.h"
namespace verdict
{
struct Svf                                                       // trapezoidal state-variable band-pass; k * v1 has gain 1 at the centre
{
    double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double sr, double hz, double q) { g = std::tan (3.14159265358979323846 * std::min (hz, sr * 0.49) / sr); k = 1.0 / q; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    inline double band (double x) { const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3; ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2; return k * v1; }
    void reset() { ic1 = ic2 = 0; }
};

class Cutter
{
public:
    // what the window shows (written by the audio thread)
    Balancer balance;      // the balance stage (its own controls and meters)
    bool midSide = false;  // the two channels are mid and side (ALLOY): the detectors listen to the first. Set before process().
    struct Meters { std::atomic<float> cutDb[kMaxCuts], costDb[kMaxCuts], nowHz[kMaxCuts]; std::atomic<float> totalCostDb { 0 }, worstCostDb { 0 }, inPeak { 0 }, outPeak { 0 }; } meters;
    std::atomic<int> hear { 0 };              // 0 the result, 1 only what is removed, 2 + i: only the band of cut i
    std::atomic<bool> bypass { false };       // the untouched sound, turned down to the loudness of the result
    std::atomic<bool> guard { true };         // never let a sample out above the input's own recent peak
    std::atomic<float> guardWork { 0 };       // how far the guard has the output turned down, in dB (0 or negative)
    // what the guard has learned so far (a gain, 1 = nothing). Kept with the project, so a bounce starts with it; forgotten with resetGuard().
    double learnedTrim() const { return guardTarget; }
    void setLearnedTrim (double g) { savedTrim = guardTarget = std::clamp (g, 0.5, 1.0); keepTrim = true; }      // (survives the next setCuts: used when a project is opened)
    // the loudest peaks the guard remembers (in, out): kept with the project, so that a reopened project sounds exactly as it did
    double guardPeakIn() const { return pkHold; } double guardPeakOut() const { return pyHold; }
    void setGuardMemory (double in, double out) { pkHold = std::clamp (in, 0.0, 100.0); pyHold = std::clamp (out, 0.0, 100.0); sinceRec = 1 << 20; guardTarget = pyHold > pkHold && pkHold > 0 ? std::max (0.5, pkHold / pyHold) : 1.0; savedTrim = 1; keepTrim = true; }
    void resetGuard() { pkHold = pyHold = 0; guardTarget = savedTrim = 1; sinceRec = 0; }

    void prepare (double sampleRate)
    {
        sr = sampleRate; ctl = std::max (8, (int) (sr / 3000.0)); balance.prepare (sr); for (int i = 0; i < kMaxCuts; ++i) { st[i] = State(); meters.cutDb[i] = 0; meters.costDb[i] = 0; meters.nowHz[i] = 0; }
        cur = CutSet(); for (int i = 0; i < kMaxCuts; ++i) configure (i);
        envFast = envSlow = 0; pkHold = 0; guardA = 1; kGuardDown = 1.0 - std::exp (-1.0 / (0.02 * sr)); recWait = (int) (0.01 * sr); pyHold = 0; guardTarget = savedTrim = 1; kGuardUp = 1.0 - std::exp (-1.0 / (1.0 * sr)); sinceRec = 0; px = py = 1e-12; match = 1; byMix = 0; hearMix = 0; count = 0; costHold = 0;
        kFast = 1.0 - std::exp (-1.0 / (0.0015 * sr)); kFastRel = 1.0 - std::exp (-1.0 / (0.012 * sr)); kSlow = 1.0 - std::exp (-1.0 / (0.06 * sr)); kLong = 1.0 - std::exp (-1.0 / (3.0 * sr)); kMix = 1.0 - std::exp (-1.0 / (0.01 * sr));
    }
    // New settings (from the audio thread, at the start of a block). Filters keep running; a cut that changes place starts closed.
    void setCuts (const CutSet& s)
    {
        bool changed = false;
        for (int i = 0; i < kMaxCuts; ++i)
        {
            const bool moved = s.c[i].on != cur.c[i].on || std::abs (s.c[i].freq - cur.c[i].freq) > 1e-6 || s.c[i].q != cur.c[i].q;
            if (moved || s.c[i].depthDb != cur.c[i].depthDb || s.c[i].mode != cur.c[i].mode) changed = true;
            cur.c[i] = s.c[i]; st[i].depth = std::clamp ((double) s.c[i].depthDb, 0.0, (double) maxDepthAt (s.c[i].freq)); if (moved) { st[i].offCents = 0; configure (i); if (! s.c[i].on) { st[i].gr = 0; st[i].g = st[i].gTarget = 1.0; } }
        }
        // the low end's own limit: all cuts below 150 Hz together may take 6 dB
        double low = 0; for (int i = 0; i < kMaxCuts; ++i) if (cur.c[i].on && cur.c[i].freq < kLowHz) low += st[i].depth; lowScale = low > 6.0 ? 6.0 / low : 1.0;
        if (changed && ! keepTrim) resetGuard();      // other cuts, other peaks: the guard starts learning again
        keepTrim = false;
    }
    bool anythingOn() const { for (int i = 0; i < kMaxCuts; ++i) if (cur.c[i].on) return true; return false; }

    // posSeconds: where in the song this block starts, or a negative number when the song is not running (then no cut is
    // held back by its parts of the song).
    void process (float* L, float* R, int n, double posSeconds)
    {
        const int hearNow = hear.load (std::memory_order_relaxed); const bool by = bypass.load (std::memory_order_relaxed); const bool any = anythingOn();
        float inPk = 0, outPk = 0; const bool guardOn = guard.load (std::memory_order_relaxed);
        const bool bal = balance.wanted() || balance.active();      // the balance stage: after the cuts, before the peak guard
        if (! any && ! bal && ! by && hearNow == 0 && byMix < 1e-6 && hearMix < 1e-6)
        {   // nothing to do: leave the samples alone, keep the meters honest
            for (int i = 0; i < n; ++i) { const float a = std::max (std::abs (L[i]), std::abs (R[i])); inPk = std::max (inPk, a); const double m = 0.5 * ((double) L[i] + R[i]); px += kLong * (m * m - px); py += kLong * (m * m - py); }
            meters.inPeak.store (inPk); meters.outPeak.store (inPk); meters.totalCostDb.store (0); for (int i = 0; i < kMaxCuts; ++i) { meters.cutDb[i].store (0, std::memory_order_relaxed); meters.costDb[i].store (0, std::memory_order_relaxed); }
            return;
        }
        for (int s = 0; s < n; ++s)
        {
            const double xl = L[s], xr = R[s], xm = midSide ? xl : 0.5 * (xl + xr); double yl = xl, yr = xr, soloL = 0, soloR = 0;
            // hits: a fast and a slow look at the level
            { const double a = std::abs (xm); envFast += (a > envFast ? kFast : kFastRel) * (a - envFast); envSlow += kSlow * (a - envSlow); if (envFast > 2.0 * envSlow + 1e-7) hit = (int) (0.004 * sr); else if (hit > 0) --hit; }
            const bool tick = (count++ % ctl) == 0;
            for (int i = 0; i < kMaxCuts; ++i)
            {
                const CutSpec& c = cur.c[i]; if (! c.on && hearNow != 2 + i) continue; State& q = st[i];
                const double bl = q.fl.band (xl), br = q.fr.band (xr);
                if (hearNow == 2 + i) { soloL = bl; soloR = br; }
                if (! c.on) continue;
                // what the band does against its neighbours (on the mono sum, so left and right get the same gain)
                const double bm = q.fm.band (xm), lo = q.nlo.band (xm), hi = q.nhi.band (xm); q.eb += q.kDet * (bm * bm - q.eb); q.en += q.kDet * (0.5 * (lo * lo + hi * hi) - q.en);
                if (c.follow) { const double u = q.up.band (xm), d = q.dn.band (xm); q.eu += q.kDet * (u * u - q.eu); q.ed += q.kDet * (d * d - q.ed); }
                if (tick) control (i, posSeconds < 0 ? -1.0 : posSeconds + s / sr);
                q.g += q.gStep; const double rem = 1.0 - q.g; const double rl = rem * bl, rr = rem * br; yl -= rl; yr -= rr;
                const double rm = 0.5 * (rl + rr); q.cost += kLong * ((2.0 * xm * rm - rm * rm) - q.cost);
            }
            if (bal) { balance.feed (xm); if (tick) balance.control (ctl / sr, posSeconds < 0 ? -1.0 : posSeconds + s / sr); balance.apply (yl, yr); }
            {   // the peak guard: the loudest peak so far of what comes in, and of what would go out; the output is turned down by their ratio
                const double ax = std::max (std::abs (xl), std::abs (xr)), ay = std::max (std::abs (yl), std::abs (yr));
                if (ax > pkHold) { if (ax > pkHold * 1.006) sinceRec = 0; pkHold = ax; }      // (only a peak clearly above the last one, 0.05 dB, counts as new)
                if (ay > pyHold) { if (ay > pyHold * 1.006) sinceRec = 0; pyHold = ay; } ++sinceRec;
                if (tick && sinceRec > recWait) guardTarget = std::min (savedTrim, pyHold > pkHold ? pkHold / pyHold : 1.0);      // (not while a new peak is still arriving)
                const double t = guardOn && (any || bal) ? guardTarget : 1.0;
                if (guardA != t) { guardA += (t < guardA ? kGuardDown : kGuardUp) * (t - guardA);      // down in 20 ms, back up over a second
                    if (std::abs (guardA - t) < 1e-7) guardA = t; }
                if (guardA < 1.0) { yl *= guardA; yr *= guardA; }
            }
            const double ym = 0.5 * (yl + yr); px += kLong * (xm * xm - px); py += kLong * (ym * ym - py);
            // what goes out: the result, or only what is removed, or one band, or the untouched sound at the result's loudness
            double ol = yl, orr = yr;
            const double hTarget = hearNow != 0 ? 1.0 : 0.0; hearMix += kMix * (hTarget - hearMix);
            if (hearMix > 1e-6) { const double hl = hearNow >= 2 ? soloL : xl - yl, hr = hearNow >= 2 ? soloR : xr - yr; ol += hearMix * (hl - ol); orr += hearMix * (hr - orr); }
            byMix += kMix * ((by ? 1.0 : 0.0) - byMix);
            if (byMix > 1e-6) { if (tick) match = std::clamp (std::sqrt (py / std::max (1e-18, px)), 0.25, 1.0); ol += byMix * (xl * match - ol); orr += byMix * (xr * match - orr); }
            inPk = std::max (inPk, (float) std::max (std::abs (xl), std::abs (xr))); outPk = std::max (outPk, (float) std::max (std::abs (ol), std::abs (orr)));
            L[s] = (float) ol; R[s] = (float) orr;
        }
        meters.inPeak.store (inPk); meters.outPeak.store (outPk); guardWork.store ((float) (20.0 * std::log10 (std::max (1e-6, guardTarget))));
        const double total = 10.0 * std::log10 (std::max (1e-18, py) / std::max (1e-18, px)); meters.totalCostDb.store ((float) std::min (0.0, total));
        costHold = std::min (total, costHold * 0.9995); meters.worstCostDb.store ((float) std::min (0.0, costHold));
        for (int i = 0; i < kMaxCuts; ++i)
        {
            const State& q = st[i]; meters.cutDb[i].store (cur.c[i].on ? (float) (-q.gr * q.part) : 0.0f, std::memory_order_relaxed); meters.nowHz[i].store (cur.c[i].on ? (float) (cur.c[i].freq * std::pow (2.0, q.offCents / 1200.0)) : 0.0f, std::memory_order_relaxed);
            meters.costDb[i].store (cur.c[i].on && px > 1e-14 ? (float) std::min (0.0, 10.0 * std::log10 (std::max (1e-3, 1.0 - q.cost / px))) : 0.0f, std::memory_order_relaxed);
        }
    }
    void resetWorst() { costHold = 0; }

private:
    struct State
    {
        Svf fl, fr, fm, nlo, nhi, up, dn; double eb = 0, en = 0, eu = 0, ed = 0, kDet = 0.01, neutralDb = 0;
        double gr = 0, g = 1, gTarget = 1, gStep = 0, depth = 0, qUsed = 20, kAtt = 0.1, kRel = 0.01, gate = 1, part = 1, offCents = 0, cost = 0; int holdLen = 0, hold = 0, followTick = 0;
    };
    double sr = 48000; int ctl = 16, count = 0, hit = 0; CutSet cur; State st[kMaxCuts]; int recWait = 480, sinceRec = 0; bool keepTrim = false; double pkHold = 0, pyHold = 0, guardA = 1, guardTarget = 1, savedTrim = 1, kGuardDown = 0, kGuardUp = 0, envFast = 0, envSlow = 0, kFast = 0, kFastRel = 0, kSlow = 0, kLong = 0, kMix = 0, px = 1e-12, py = 1e-12, match = 1, byMix = 0, hearMix = 0, lowScale = 1, costHold = 0;

    void configure (int i)
    {
        const CutSpec& c = cur.c[i]; State& q = st[i]; const double f = std::clamp (c.freq * std::pow (2.0, q.offCents / 1200.0), 20.0, sr * 0.45);
        q.qUsed = std::clamp ((double) c.q, 2.0, (double) maxQAt (c.freq)); q.depth = std::clamp ((double) c.depthDb, 0.0, (double) maxDepthAt (c.freq));
        q.fl.set (sr, f, q.qUsed); q.fr.set (sr, f, q.qUsed); q.fm.set (sr, f, q.qUsed); const double nq = 4.0; q.nlo.set (sr, f * std::pow (2.0, -0.5), nq); q.nhi.set (sr, std::min (sr * 0.45, f * std::pow (2.0, 0.5)), nq);
        const double dq = std::min (q.qUsed, 40.0); q.up.set (sr, f * std::pow (2.0, 35.0 / 1200.0), dq); q.dn.set (sr, f * std::pow (2.0, -35.0 / 1200.0), dq);
        // even sound (noise) puts energy in a band in proportion to its width: that is "no excess"
        q.neutralDb = 10.0 * std::log10 ((f / q.qUsed) / (0.5 * (f * std::pow (2.0, -0.5) + f * std::pow (2.0, 0.5)) / nq));
        // speeds, in periods of the cut's own frequency: the look at the band 3 periods (8 ms at least), opening 4 (5 ms), closing 12 (60 ms)
        const double per = 1.0 / std::max (20.0, c.freq); q.kDet = 1.0 - std::exp (-1.0 / (std::max ({ 0.008, 3.0 * per, 1.5 * q.qUsed * per }) * sr));      // ...and long enough for a narrow band's own flutter
        q.kAtt = 1.0 - std::exp (-ctl / (std::max (0.005, 4.0 * per) * sr)); q.kRel = 1.0 - std::exp (-ctl / (std::max (0.06, 12.0 * per) * sr)); q.holdLen = (int) (std::max (0.025, 5.0 * per) * sr / ctl);
    }
    // every few samples: decide how far the cut should be open, and move towards it
    void control (int i, double pos)
    {
        const CutSpec& c = cur.c[i]; State& q = st[i];
        double want = q.depth * (c.freq < kLowHz ? lowScale : 1.0);
        if (c.mode != 2)
        {   // the band against its neighbours; 2.5 dB above "no excess" is let through, 1.4 times the rest is taken, up to the depth
            const double excess = 10.0 * std::log10 ((q.eb + 1e-20) / (q.en + 1e-20)) - q.neutralDb; want = std::clamp (1.4 * (excess - 2.5), 0.0, want);      // (a band's average understates a resonance's top by about a third)
            if (q.eb < 1e-13) want = 0;      // silence: closed
        }
        if (c.mode == 1) { if (hit > 0) q.hold = q.holdLen; if (q.hold > 0) { --q.hold; want = 0; q.gr *= 0.3; } }      // tail only: shut within a millisecond when a hit comes, and held shut while it passes
        // its parts of the song (100 ms to come and go)
        bool in = true; if (pos >= 0 && c.parts > 0) { in = false; for (int k = 0; k < c.parts; ++k) if (pos >= c.from[k] && pos < c.to[k]) { in = true; break; } }
        { const double step = ctl / (0.1 * sr); q.part = in ? std::min (1.0, q.part + step) : std::max (0.0, q.part - step); }
        q.gr += (want > q.gr ? q.kAtt : q.kRel) * (want - q.gr); if (q.gr < 1e-4 && want == 0) q.gr = 0;
        const double shown = q.gr * q.part;      // outside its parts of the song the cut is shut, whatever the band does
        q.gTarget = shown <= 0 ? 1.0 : std::pow (10.0, -shown / 20.0); q.gStep = (q.gTarget - q.g) / ctl;
        if (shown <= 0 && std::abs (q.g - 1.0) < 1e-9) { q.g = 1.0; q.gStep = 0; }      // closed means exactly 1
        if (c.follow && ++q.followTick >= 8)
        {   // ride the tone: towards the stronger of two bands 35 cents either side, 60 cents a second at most, 120 cents at most
            q.followTick = 0; const double sum = q.eu + q.ed; if (sum > 1e-14 && q.eb > q.en * 0.25) { const double d = (q.eu - q.ed) / sum, step = 60.0 * 8.0 * ctl / sr; const double was = q.offCents; q.offCents = std::clamp (q.offCents + std::clamp (d * 4.0, -1.0, 1.0) * step, -120.0, 120.0); if (std::abs (q.offCents - was) > 0.01) configure (i); }
        }
    }
};
}
