#pragma once
// QUENCH: a track compressor that sets itself.
// You pick a job and turn AMOUNT. The engine measures the track (how loud its loud and quiet parts are, how fast its
// hits rise, how far apart they are) and works out threshold, ratio, attack, release, knee and make-up from that.
// Every one of those can be taken over by hand; a value taken over stays put until it is handed back.
// No JUCE in here, no allocation in process().
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace qn
{
enum Job { Level, Punch, Tame, UpFront, Glue, kJobs };
enum Character { Clean, Warm, Grit, kCharacters };
enum Setting { Thresh, Ratio, Attack, Release, Knee, Ahead, Mix, Makeup, Range, Hold, kSettings };

struct Span { double lo, hi, def; };
inline Span range (int s)
{
    static const Span r[kSettings] = { { -60, 0, -18 }, { 1, 100, 3 }, { 0.005, 250, 10 }, { 10, 2000, 150 }, { 0, 36, 6 }, { 0, 20, 0 }, { 0, 100, 100 }, { -12, 24, 0 }, { 1, 40, 40 }, { 0, 500, 0 } };
    return r[std::clamp (s, 0, (int) kSettings - 1)];
}

struct Control
{
    int job = Level, character = Clean;
    double amount = 0.5;                                 // 0..1
    bool isAuto[kSettings] = { true, true, true, true, true, true, true, true, true, true };
    double value[kSettings] = { -18, 3, 10, 150, 6, 0, 100, 0, 40, 0 };     // the hand-set values (dB, :1, ms, ms, dB, ms, %, dB, dB, ms)
    double scLow = 90, scHz = 3000, scDb = 0, scHigh = 20000;   // what the detector listens to: a low cut, a bell and a high cut
    bool ext = false, link = true, listen = false, delta = false;
    bool lock = false;                                   // what was learned about the track stays as it is
    bool safe = false;                                   // a soft ceiling at -0.1 dBFS on the way out
    double beat = 0, ppq = 0, bpm = 120; bool playing = false;   // beat > 0: the song's beat drives it (a pulse every `beat` quarter notes) instead of a sound
};

struct Meters
{
    std::atomic<float> in { -100 }, out { -100 }, gr { 0 };          // dBFS, dBFS, dB held back
    std::atomic<float> set[kSettings];                                // the values in use right now
    std::atomic<float> rise { 5 }, gap { 300 }, loud { -18 }, quiet { -36 };
    std::atomic<bool> learned { false };
    Meters() { for (int i = 0; i < kSettings; ++i) set[i] = (float) range (i).def; }
};

// The picture: one column every 10 ms, the last 5 seconds. Written by the audio thread, read by the window.
struct History
{
    static constexpr int kN = 512;
    float in[kN] = {}, out[kN] = {}, gr[kN] = {};
    std::atomic<int> head { 0 };
    std::atomic<uint32_t> count { 0 };
    void clear() { for (int i = 0; i < kN; ++i) { in[i] = out[i] = -100; gr[i] = 0; } head = 0; count = 0; }
};

inline double dbToGain (double db) { return std::exp (db * 0.11512925464970229); }                        // (exp is far cheaper than pow)
inline double gainToDb (double g) { return 8.685889638065037 * std::log (std::max (g, 1.0e-7)); }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {};
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    inline double run (int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
    void highpass (double sr, double f, double q)
    {
        const double w = 2 * 3.14159265358979323846 * std::clamp (f, 10.0, sr * 0.45) / sr, cs = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (1 + cs) / 2 / a0; b1 = -(1 + cs) / a0; b2 = b0; a1 = -2 * cs / a0; a2 = (1 - al) / a0;
    }
    void lowpass (double sr, double f, double q)
    {
        const double w = 2 * 3.14159265358979323846 * std::clamp (f, 10.0, sr * 0.45) / sr, cs = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (1 - cs) / 2 / a0; b1 = (1 - cs) / a0; b2 = b0; a1 = -2 * cs / a0; a2 = (1 - al) / a0;
    }
    void bell (double sr, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2 * 3.14159265358979323846 * std::clamp (f, 10.0, sr * 0.45) / sr, cs = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * cs / a0; b2 = (1 - al * A) / a0; a1 = -2 * cs / a0; a2 = (1 - al / A) / a0;
    }
};

// what the detector hears at frequency f (dB), for the drawing in the drawer
inline double listenCurveDb (double f, double scLow, double scHz, double scDb, double scHigh = 20000)
{
    const double r = f / std::max (10.0, scLow), hp = (r * r) / std::sqrt (1 + r * r * r * r);          // 12 dB/oct Butterworth
    const double x = std::log2 (f / std::max (20.0, scHz));
    const double r2 = f / std::max (100.0, scHigh), lp = scHigh < 19000 ? 1 / std::sqrt (1 + r2 * r2 * r2 * r2) : 1.0;
    return gainToDb (hp) + gainToDb (lp) + scDb / (1 + x * x * 2.2);                                    // (close to the bell at Q 1)
}

// ---- measuring the track
struct Listener
{
    double sr = 48000; int frameLen = 12, fill = 0; double framePk = 0;
    double q10 = -36, q50 = -24, q90 = -18, q99 = -12; int64_t active = 0;
    double fast = -100, slow = -100; bool inHit = false; double hitPk = -100; int hitPkAge = 0, hitLen = 0, sinceOnset = 100000, sinceAny = 100000;
    double rise = 5, gap = 300; int hits = 0;

    void prepare (double sampleRate) { sr = sampleRate; frameLen = std::max (1, (int) std::lround (sr / 4000.0)); reset(); }
    void reset()
    {
        fill = 0; framePk = 0; q10 = -36; q50 = -24; q90 = -18; q99 = -12; active = 0;
        fast = slow = -100; inHit = false; sinceOnset = sinceAny = 100000; rise = 5; gap = 300; hits = 0;
    }
    bool learned() const { return active > 4000; }                                     // a second of sound
    inline void push (double absLevel)
    {
        framePk = std::max (framePk, absLevel);
        if (++fill < frameLen) return;
        frame (gainToDb (framePk)); fill = 0; framePk = 0;
    }
    void frame (double db)
    {
        ++sinceOnset; ++sinceAny;
        if (db > -60)
        {
            // where the track's quiet, middle, loud and peak levels sit: each estimate steps towards its quantile
            if (active == 0) { q10 = q50 = q90 = q99 = db; }
            const double step = std::max (0.0008, 0.5 * std::exp (-(double) active / 2500.0));
            auto move = [&] (double& e, double q) { e += step * (db > e ? q : q - 1.0) * 2.0; };
            move (q10, 0.10); move (q50, 0.50); move (q90, 0.90); move (q99, 0.99);
            ++active;
        }
        // the hits: a fast follower against a slow one
        fast = db > fast ? db : fast - 0.12;                                           // falls 480 dB/s
        slow += (db > slow ? 0.012 : 0.004) * (db - slow);
        if (! inHit)
        {
            if (fast - slow > 7.0 && db > -50 && sinceOnset > 200)                    // (50 ms apart at least)
            {
                if (sinceOnset < 8000) { const double ioi = std::clamp (sinceOnset * 0.25, 60.0, 2000.0); gap += (hits < 3 ? 0.5 : 0.15) * (ioi - gap); }
                inHit = true; hitPk = db; hitPkAge = 0; hitLen = 0; sinceOnset = 0; sinceAny = 0;
            }
        }
        else
        {
            ++hitLen;
            if (db > hitPk) { hitPk = db; hitPkAge = 0; } else ++hitPkAge;
            if (hitPkAge > 12 || hitLen > 320)                                         // no higher for 3 ms: that was the top
            {
                // how long the front took: from where it broke out of the sound before it, to its top
                const double ms = std::clamp ((hitLen - hitPkAge + 0.5) * 0.25, 0.25, 80.0);
                rise += (hits < 3 ? 0.5 : 0.15) * (ms - rise); ++hits; inHit = false;
            }
        }
        if (sinceAny > 12000) { rise += 0.0002 * (15.0 - rise); gap += 0.0002 * (500.0 - gap); }       // nothing hits: a held sound
    }
};

// ---- the settings a job gives, from what was measured
struct Plan { double v[kSettings]; };
inline Plan plan (int job, double a, const Listener& L)
{
    a = std::clamp (a, 0.0, 1.0);
    const double peak = std::max (L.q99, L.q90 + 1), loud = std::max (L.q90, peak - 8), span = std::clamp (L.q90 - L.q10, 6.0, 18.0), rise = L.rise, gap = L.gap, k = std::pow (a, 0.8);
    Plan p; p.v[Ahead] = 0; p.v[Mix] = 100; p.v[Makeup] = 0; p.v[Range] = 40; p.v[Hold] = 0;
    switch (job)
    {
        default:
        case Level:    // even out a performance: under the loud parts, medium ratio, soft knee, recovers between phrases
            p.v[Thresh] = loud - 1 - a * (span * 0.5 + 3); p.v[Ratio] = 1 + 3.5 * k; p.v[Attack] = std::clamp (rise * 1.5 + 3, 4.0, 40.0);
            p.v[Release] = std::clamp (gap * 0.6, 90.0, 600.0); p.v[Knee] = 12; break;
        case Punch:    // let the hit through, squeeze what follows
            p.v[Thresh] = loud - 2 - a * 14; p.v[Ratio] = 1 + 5 * k; p.v[Attack] = std::clamp (rise * 2 + 8, 10.0, 60.0);
            p.v[Release] = std::clamp (gap * 0.35, 40.0, 250.0); p.v[Knee] = 4; break;
        case Tame:     // catch only the peaks, fast
            p.v[Thresh] = peak - 0.5 - a * 12; p.v[Ratio] = 1 + 11 * k; p.v[Attack] = std::clamp (rise * 0.3, 0.05, 3.0);
            p.v[Release] = std::clamp (gap * 0.25, 30.0, 150.0); p.v[Knee] = 3; p.v[Ahead] = 1; break;
        case UpFront:  // dense and close: deep under the loud parts, low ratio, wide knee; the make-up brings the detail up
            p.v[Thresh] = loud - 4 - a * (span * 0.7 + 4); p.v[Ratio] = 1 + 2.2 * k; p.v[Attack] = std::clamp (rise + 2, 3.0, 20.0);
            p.v[Release] = std::clamp (gap * 0.4, 60.0, 300.0); p.v[Knee] = 18; break;
        case Glue:     // slow and gentle
            p.v[Thresh] = loud - 1 - a * 10; p.v[Ratio] = 1 + 1.6 * k; p.v[Attack] = std::clamp (rise * 3 + 15, 20.0, 80.0);
            p.v[Release] = std::clamp (gap, 150.0, 800.0); p.v[Knee] = 10; break;
    }
    p.v[Thresh] = std::clamp (p.v[Thresh], -60.0, 0.0);
    return p;
}

// ---- the compressor
class Engine
{
public:
    Meters meters; History history;

    void prepare (double sampleRate, int)
    {
        sr = sampleRate; listener.prepare (sr);
        cap = 1; while (cap < (int) (sr * 0.022) + 64) cap <<= 1;
        for (auto& d : delay) d.assign ((size_t) cap, 0.0f);
        colLen = std::max (1, (int) std::lround (sr * 0.01));
        reset();
    }
    void reset()
    {
        listener.reset(); hp.reset(); bell.reset(); lpf.reset(); fLow = fHz = fDb = fHigh = -1.0e9; hold[0] = hold[1] = 0; for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        wp = 0; dCur = dNew = 0; xf = 0; env[0] = env[1] = 0; rms[0] = rms[1] = 0; msDry = msWet = 0; seen = 0; mk = 0; mkG = 1; topDry = topWet = 0; first = true;
        for (int c = 0; c < 2; ++c) { satX[c] = satF[c] = 0; dcX[c] = dcY[c] = 0; }
        colFill = 0; colIn = colOut = 0; colGr = 0; pkIn = pkOut = 0; grMax = 0; mixS = 1; thS = -18; history.clear();
        for (int i = 0; i < kSettings; ++i) cur[i] = range (i).def;
    }
    int latency() const { return dNew; }
    const Listener& listening() const { return listener; }

    // L, R: the track, changed in place. scL, scR: what to listen to (the track itself, or the sidechain input).
    void process (float* L, float* R, const float* scL, const float* scR, int n, const Control& c)
    {
        const double pi = 3.14159265358979323846;
        const bool cut = c.scHigh < 19000 && c.scHigh < sr * 0.45;
        if (c.scLow != fLow || c.scHz != fHz || c.scDb != fDb || c.scHigh != fHigh)
        {   // the listening filters are worked out again only when one of them was moved
            fLow = c.scLow; fHz = c.scHz; fDb = c.scDb; fHigh = c.scHigh;
            hp.highpass (sr, c.scLow, 0.7071); bell.bell (sr, c.scHz, 1.0, std::clamp (c.scDb, -12.0, 12.0)); if (cut) lpf.lowpass (sr, c.scHigh, 0.7071);
        }

        // the settings for this block: the job's plan where a value is on auto, the hand-set value where it is not
        Listener fixed; fixed.q10 = -30; fixed.q50 = -12; fixed.q90 = -3; fixed.q99 = 0; fixed.rise = listener.rise; fixed.gap = listener.gap;   // (the beat's pulse is always full level)
        const Plan pl = plan (c.job, c.amount, c.beat > 0 ? fixed : listener);
        const double glide = first ? 1.0 : 1 - std::exp (-(double) n / (0.25 * sr));
        for (int i = 0; i < kSettings; ++i)
        {
            if (i == Makeup) continue;
            const double want = c.isAuto[i] ? pl.v[i] : std::clamp (c.value[i], range (i).lo, range (i).hi);
            cur[i] = (c.isAuto[i] && i != Ahead) ? cur[i] + glide * (want - cur[i]) : want;
        }
        first = false;
        const int ch = c.character;
        const double ratio = std::max (1.0, cur[Ratio]), knee = std::max (0.0, cur[Knee]), slope = 1.0 / ratio - 1.0;
        const double attMs = cur[Attack] * (ch == Grit ? 0.6 : ch == Warm ? 1.3 : 1.0), relMs = cur[Release] * (ch == Grit ? 0.7 : 1.0);
        const double aA = 1 - std::exp (-1.0 / (std::max (0.003, attMs) * 0.001 * sr)), aR0 = 1 - std::exp (-1.0 / (std::max (5.0, relMs) * 0.001 * sr));
        const double aRms = 1 - std::exp (-1.0 / (0.008 * sr)), maxRed = std::clamp (cur[Range], 1.0, 40.0) >= 39.95 ? 1.0e9 : cur[Range];
        const int holdN = (int) (std::max (0.0, cur[Hold]) * 0.001 * sr); const double ppqPer = c.bpm / 60.0 / sr;
        const double thTarget = cur[Thresh], mixTarget = std::clamp (cur[Mix] / 100.0, 0.0, 1.0), dTh = (thTarget - thS) / n, dMix = (mixTarget - mixS) / n;
        const int want = std::clamp ((int) std::lround (cur[Ahead] * 0.001 * sr), 0, cap - 8);
        if (want != dNew && xf == 0) { dNew = want; xf = kXf; }                       // a new look-ahead is faded in over a few samples
        const double satAmt = ch == Clean ? 0.0 : std::min (1.0, c.amount * 3.0), drive = ch == Warm ? 0.6 : 1.3, bias = ch == Warm ? 0.12 : 0.0;
        const double dcR = 1 - 2 * pi * 5.0 / sr;
        const bool autoMk = c.isAuto[Makeup];
        const double mkGlide = 1 - std::exp (-1.0 / (0.4 * sr));
        if (! autoMk) mk = std::clamp (c.value[Makeup], -12.0, 24.0);
        double mkTarget = dbToGain (mk);
        double sumDry = 0, sumWet = 0, blkDry = 0, blkWet = 0;
        const double tanhBias = std::tanh (bias);
        const double quietLin = dbToGain (std::min (thS, thTarget) - knee * 0.5 - 0.01);   // below this level nothing is held back: no need to work out its dB

        for (int i = 0; i < n; ++i)
        {
            const double x[2] = { L[i], R[i] };
            // what it listens to
            double s[2] = { scL[i], scR[i] };
            if (c.beat > 0)
            {   // the beat drives it: a full-level pulse over the first tenth of every division
                const double ph = std::fmod (c.ppq + i * ppqPer, c.beat) / c.beat; s[0] = s[1] = (c.playing && ph >= 0 && ph < 0.1) ? 1.0 : 0.0;
            }
            else for (int k = 0; k < 2; ++k) { s[k] = bell.run (k, hp.run (k, s[k])); if (cut) s[k] = lpf.run (k, s[k]); }
            double lev[2];
            for (int k = 0; k < 2; ++k)
            {
                const double a = std::abs (s[k]);
                if (ch == Warm) { rms[k] += aRms * (a * a - rms[k]); lev[k] = std::sqrt (std::max (0.0, rms[k])) * 1.4142; } else lev[k] = a;
            }
            const double both = std::max (lev[0], lev[1]);
            if (! (c.lock && listener.learned()) && c.beat <= 0) listener.push (std::max (std::abs (s[0]), std::abs (s[1])));
            if (c.link) lev[0] = lev[1] = both;

            thS += dTh; mixS += dMix;
            double g[2];
            for (int k = 0; k < 2; ++k)
            {
                double red = 0;                                                        // dB to take off
                if (lev[k] > quietLin)
                {
                    const double over = gainToDb (lev[k]) - thS;
                    if (2 * over > knee) red = -slope * over;
                    else if (2 * over > -knee && knee > 0) { const double t = over + knee / 2; red = -slope * t * t / (2 * knee); }
                    red = std::min (red, maxRed);
                }
                // the reduction follows: quickly up (attack), waits (hold), slowly back (release)
                double aR = aR0;
                if (ch == Warm) aR = aR0 / (1 + 1.5 * std::min (1.0, env[k] / 12.0));  // deeper holds longer, like an optical cell
                if (red > env[k]) { env[k] += aA * (red - env[k]); hold[k] = holdN; } else if (hold[k] > 0) --hold[k]; else env[k] += aR * (red - env[k]);
                if (env[k] < 1.0e-6) env[k] = 0;
                g[k] = env[k] > 0 ? dbToGain (-env[k]) : 1.0;
                if (c.link) { env[1] = env[0]; hold[1] = hold[0]; g[1] = g[0]; break; }
            }

            // the track, as late as the look-ahead
            delay[0][(size_t) wp] = (float) x[0]; delay[1][(size_t) wp] = (float) x[1];
            double d[2];
            for (int k = 0; k < 2; ++k)
            {
                d[k] = delay[k][(size_t) ((wp - dNew) & (cap - 1))];
                if (xf > 0) { const double w = (double) xf / kXf; d[k] = d[k] * (1 - w) + delay[k][(size_t) ((wp - dCur) & (cap - 1))] * w; }
            }
            if (xf > 0 && --xf == 0) dCur = dNew;
            wp = (wp + 1) & (cap - 1);

            double wet[2], out[2];
            for (int k = 0; k < 2; ++k)
            {
                wet[k] = d[k] * g[k];
                if (satAmt > 0)
                {   // the colour: a soft curve, drawn without aliasing (the average of the curve between two samples)
                    const double u = wet[k] * drive + bias, F = lnCosh (u), du = u - satX[k];
                    double y = std::abs (du) > 1.0e-5 ? (F - satF[k]) / du : std::tanh (0.5 * (u + satX[k]));
                    satX[k] = u; satF[k] = F;
                    y = (y - tanhBias) / drive;
                    const double hpY = y - dcX[k] + dcR * dcY[k]; dcX[k] = y; dcY[k] = hpY;
                    wet[k] += satAmt * (hpY - wet[k]);
                }
            }
            sumDry += d[0] * d[0] + d[1] * d[1]; sumWet += wet[0] * wet[0] + wet[1] * wet[1];
            blkDry = std::max (blkDry, std::max (std::abs (d[0]), std::abs (d[1]))); blkWet = std::max (blkWet, std::max (std::abs (wet[0]), std::abs (wet[1])));
            mkG += mkGlide * (mkTarget - mkG);
            const double gr = std::max (env[0], env[1]);
            for (int k = 0; k < 2; ++k)
            {
                if (c.listen) out[k] = s[k];
                else if (c.delta) out[k] = d[k] - d[k] * g[k];                         // only what is held back
                else out[k] = d[k] * (1 - mixS) + wet[k] * mkG * mixS;
                if (c.safe && ! c.listen && ! c.delta) { const double m = std::abs (out[k]); if (m > 0.7) out[k] = std::copysign (0.7 + 0.2885 * std::tanh ((m - 0.7) / 0.2885), out[k]); }
            }
            L[i] = (float) out[0]; R[i] = (float) out[1];

            // the meters and the picture
            const double pi_ = std::max (std::abs (d[0]), std::abs (d[1])), po = std::max (std::abs (out[0]), std::abs (out[1]));
            pkIn = std::max (pkIn, pi_); pkOut = std::max (pkOut, po); grMax = std::max (grMax, gr);
            colIn = std::max (colIn, pi_); colOut = std::max (colOut, po); colGr = std::max (colGr, gr);
            if (++colFill >= colLen)
            {
                const int h = history.head.load (std::memory_order_relaxed);
                history.in[h] = (float) gainToDb (colIn); history.out[h] = (float) gainToDb (colOut); history.gr[h] = (float) colGr;
                history.head.store ((h + 1) & (History::kN - 1), std::memory_order_release); history.count.fetch_add (1, std::memory_order_relaxed);
                colFill = 0; colIn = colOut = 0; colGr = 0;
            }
        }

        // make-up on auto: as loud out as in, measured over the last seconds (quiet passages are skipped, so it holds through gaps)
        const double bDry = sumDry / (2.0 * n), bWet = sumWet / (2.0 * n);
        if (bDry > 1.0e-6)
        {
            const double secs = (double) n / sr; seen += secs;
            const double w = seen < 8.0 ? secs / seen : 1 - std::exp (-secs / 8.0);
            msDry += w * (bDry - msDry); msWet += w * (bWet - msWet);
            // ...but never so much that the peaks end up more than 3 dB over the ones that came in (TAME: not over them at all)
            const double keep = std::exp (-secs / 6.0); topDry = std::max (blkDry, topDry * keep); topWet = std::max (blkWet, topWet * keep);
            if (autoMk && msWet > 1.0e-12)
                mk = std::clamp (std::min (10.0 * std::log10 (msDry / msWet), topWet > 1.0e-9 ? gainToDb (topDry / topWet) + (c.job == Tame ? 0.0 : 3.0) : 24.0), 0.0, 24.0);
        }
        cur[Makeup] = mk;

        const double fall = std::exp (-(double) n / (0.3 * sr));
        auto fallTo = [fall] (std::atomic<float>& m, double v) { const double db = gainToDb (v), was = m.load (std::memory_order_relaxed); m.store ((float) std::max (db, was - (1 - fall) * 60.0), std::memory_order_relaxed); };
        fallTo (meters.in, pkIn); fallTo (meters.out, pkOut); pkIn = pkOut = 0;
        meters.gr.store ((float) grMax, std::memory_order_relaxed); grMax = 0;
        for (int i = 0; i < kSettings; ++i) meters.set[i].store ((float) cur[i], std::memory_order_relaxed);
        meters.rise.store ((float) listener.rise); meters.gap.store ((float) listener.gap); meters.loud.store ((float) listener.q90); meters.quiet.store ((float) listener.q10);
        meters.learned.store (listener.learned());
    }

private:
    static inline double lnCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453; }
    static constexpr int kXf = 96;
    double sr = 48000; Listener listener; Biquad hp, bell, lpf; int hold[2] = {}; double fLow = -1.0e9, fHz = -1.0e9, fDb = -1.0e9, fHigh = -1.0e9;
    std::vector<float> delay[2]; int cap = 1, wp = 0, dCur = 0, dNew = 0, xf = 0;
    double env[2] = {}, rms[2] = {}, cur[kSettings] = {}, thS = -18, mixS = 1;
    double satX[2] = {}, satF[2] = {}, dcX[2] = {}, dcY[2] = {};
    double msDry = 0, msWet = 0, seen = 0, mk = 0, mkG = 1, topDry = 0, topWet = 0; bool first = true;
    int colLen = 480, colFill = 0; double colIn = 0, colOut = 0, colGr = 0, pkIn = 0, pkOut = 0, grMax = 0;
};
} // namespace qn
