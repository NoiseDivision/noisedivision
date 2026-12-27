#pragma once
// ALLIGATER's sound: six lanes of drawn curves (GATE, DUCK, FILTER, TIME, WIDTH, CRUSH) on the whole sound and on three
// bands, played from the song, from MIDI or from the sound's own notes. Zero latency. JUCE-free.
//
//   the whole sound:  [bands: each CRUSH > FILTER > GATE x DUCK > WIDTH] > TIME > CRUSH > FILTER > GATE x DUCK > WIDTH
//                     + GHOST (what the gates took away, as a soft echo) > LEVEL GUARD > MIX
#include "Curve.h"

namespace ag
{
constexpr double kPi = 3.14159265358979323846;

struct Settings
{
    int pattern = 0, trigger = 0;                  // trigger: 0 the song, 1 MIDI notes, 2 the sound's own notes
    double swing = 0, mix = 1, outGain = 1;
    bool on[kBands][kLanes] {};
    double laneMix[kLanes] { 1, 1, 1, 1, 1, 1 };
    double gateDepth = 1;                          // GATE: how far it closes (0..1)
    double smooth[kBands][kLanes] = {};            // SMOOTH of each lane (0..100 %): the curve's output through two lags, in beats
    double duckDepthDb = -24; int duckTrig = 0;    // DUCK: 0 plays with the others, 1 the sidechain restarts it
    int filterType = 0; double filterLo = 200, filterHi = 14000, filterRes = 0.18;   // 0 low-pass, 1 high-pass, 2 band-pass (24 dB/oct)
    int widthMode = 0; double widthAmt = 0.7, panAmt = 0.4; bool lowsMono = true;   // 0 width, 1 pan, 2 both
    int crushBits = 6; double crushRate = 11000, crushDrive = 0.3;
    double lowX = 180, highX = 2400;
    bool levelGuard = true; double clickMs = 0.8;
    bool follow = false; double followReachMs = 30, followListen = 0.6;
    bool ghost = false; double ghostBeats = 0.75, ghostLevel = 0.2, ghostFb = 0.35;
    int varEvery = 0, varMode = 0;                 // VARIATION: every N bars (0 off); 0 a fill, 1 dropped steps
    bool chainOn = false; int chainBars = 2; int chain[4] { 0, 0, 1, 0 };
    int midiLane = -1;                             // MIDI OUT: the lane sent as a CC (-1 none)
};

struct Transport { bool has = false, playing = false; double ppq = 0, bpm = 120, barBeats = 4; };
struct Event { int pos = 0; int note = 0; };       // a MIDI note-on

// ---------------------------------------------------------------------------------------------------------------- small parts
struct Svf   // a 2-pole state-variable filter (TPT), one channel
{
    double ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    // mode 0 low, 1 high, 2 band
    inline double run (double x, double g, double k, int mode)
    {
        const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return mode == 0 ? v2 : mode == 1 ? x - k * v1 - v2 : v1;
    }
};
struct Lr4   // a Linkwitz-Riley 4th-order split, one channel
{
    Svf l1, l2, h1, h2;
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
    inline void split (double x, double g, double& lo, double& hi) { const double k = 1.41421356; lo = l2.run (l1.run (x, g, k, 0), g, k, 0); hi = h2.run (h1.run (x, g, k, 1), g, k, 1); }
};
struct Onset   // a note start: a fast follower jumps above a slow one
{
    double fast = 0, slow = 0, aAtt = 1, aRel = 1, aSlow = 1; int hold = 0, holdLen = 1;
    void prepare (double sr) { aAtt = 1 - std::exp (-1 / (0.001 * sr)); aRel = 1 - std::exp (-1 / (0.02 * sr)); aSlow = 1 - std::exp (-1 / (0.08 * sr)); holdLen = (int) (0.06 * sr); reset(); }
    void reset() { fast = slow = 0; hold = 0; }
    inline bool step (double x, double ratio)
    {
        const double e = std::abs (x);
        fast += (e > fast ? aAtt : aRel) * (e - fast); slow += aSlow * (e - slow);
        if (hold > 0) { --hold; slow = std::max (slow, fast); return false; }     // (the note's own attack can't fire it again)
        if (fast > slow * ratio && fast > 0.003) { hold = holdLen; slow = fast; return true; }      // (re-armed only by a new jump)
        return false;
    }
};

// ---------------------------------------------------------------------------------------------------------------- a chain of lanes
// What one band (or the whole sound) does with its lane values, per sample.
struct Chain
{
    Svf fL[2], fR[2];                 // FILTER: two stages
    double fc = -1;                    // the cutoff, smoothed (Hz)
    double g1 = 1, g2 = 1, d1 = 1, d2 = 1;   // GATE and DUCK gains, smoothed in two stages
    double holdL = 0, holdR = 0, holdPh = 0; // CRUSH
    double sLp1 = 0, sLp2 = 0;         // WIDTH: the side's lows
    double wv = 0.5;                   // WIDTH, smoothed
    // worked out again only when what they come from moves (pow and tan are the dearest steps per sample)
    double wantV = -1, wantLo = 0, wantHi = 0, wantLog = 0, want = 0;   // FILTER: the cutoff the curve asks for
    double gFc = -1, g = 0;                                 // FILTER: the coefficient at the cutoff gFc
    double duckV = -1, duckDb = 0, duckGain = 1;            // DUCK: the gain the curve asks for
    double crushDrive = -1, crushNorm = 1;                  // CRUSH: 1 / tanh (drive)
    void reset() { for (auto* f : { &fL[0], &fL[1], &fR[0], &fR[1] }) f->reset(); fc = -1; g1 = g2 = d1 = d2 = 1; holdL = holdR = holdPh = 0; sLp1 = sLp2 = 0; wv = 0.5;
                   wantV = -1; gFc = -1; duckV = -1; crushDrive = -1; }
};

class Engine
{
public:
    void prepare (double sampleRate, int)
    {
        sr = sampleRate > 0 ? sampleRate : 48000;
        int n = 1; while (n < (int) (sr * 5)) n <<= 1;      // TIME: at least 5 s (a stop can lag that far behind)
        timeL.assign ((size_t) n, 0.0f); timeR.assign ((size_t) n, 0.0f); tMask = n - 1;
        n = 1; while (n < (int) (sr * 2.7)) n <<= 1;        // GHOST: at least 2.7 s (2 beats down to 45 BPM)
        ghL.assign ((size_t) n, 0.0f); ghR.assign ((size_t) n, 0.0f); gMask = n - 1;
        inOnset.prepare (sr); scOnset.prepare (sr);
        cGuardA = 1 - std::exp (-1 / (0.4 * sr)); cPkRel = std::exp (-1 / (0.3 * sr)); cClickMs = cLowX = cHighX = cSmBpm = -1; for (auto& r : cSmooth) for (auto& x : r) x = -1;
        aSc = 1 - std::exp (-2 * kPi * 150 / sr); aGhost = 1 - std::exp (-2 * kPi * 3500 / sr); aSide = 1 - std::exp (-2 * kPi * 120 / sr); aFc = 1 - std::exp (-1 / (0.0015 * sr));
        reset();
    }
    void reset()
    {
        for (auto& c : chains) c.reset();
        for (auto& r : smOn) for (auto& x : r) x = false;
        for (auto& x : xo) x.reset();
        for (auto& x : xo2) x.reset();
        std::fill (timeL.begin(), timeL.end(), 0.0f); std::fill (timeR.begin(), timeR.end(), 0.0f); tw = 0; cur = Reader {}; prev = Reader {}; xf = 0;
        std::fill (ghL.begin(), ghL.end(), 0.0f); std::fill (ghR.begin(), ghR.end(), 0.0f); gw = 0; ghZeroLeft = 0; ghLp = 0; ghRp = 0;
        inOnset.reset(); scOnset.reset(); scLp1 = scLp2 = 0;
        freePos = 0; trigPos = 0; duckPos = 1e9; sinceOnset = 1e9; midiPattern = -1; lastParamPattern = -1;
        msIn = msOut = 0; pkIn = pkWet = 0; guard = 1;
        waiting = false; followOff = 0; earlyEdge = -1; teLast = -1;
        std::fill (std::begin (hints), std::end (hints), -1);
    }
    double samplesPerBeat (double bpm) const { return sr * 60.0 / std::max (1.0, bpm); }

    // ---- what the window shows (written here, read there)
    std::atomic<float> peakL { 0 }, peakR { 0 }, guardDb { 0 };
    std::atomic<int> playingPattern { 0 };
    std::atomic<double> lanePos[kBands][kLanes] {};      // where each lane is (beats from its start)
    std::atomic<float> laneVal[kBands][kLanes] {};
    std::atomic<double> songBeats { 0 };
    std::atomic<int> midiValue { -1 };                    // MIDI OUT's value at the end of the block (0..127)

    // ---- the sound behind the curve: the window says which lane it shows; each bin is a slice of that lane's length,
    // holding the lowest and highest sample that went in and came out while the lane was in that slice (the last pass)
    static constexpr int kScopeBins = 640;
    std::atomic<int> scopeBand { 0 }, scopeLane { 0 };
    std::atomic<float> scopeInLo[kScopeBins] {}, scopeInHi[kScopeBins] {}, scopeOutLo[kScopeBins] {}, scopeOutHi[kScopeBins] {};
    // ---- the last 4096 samples in and out (mono), for the window's spectrum behind the band splits
    static constexpr int kSpecN = 4096;
    float specIn[kSpecN] {}, specOut[kSpecN] {}; std::atomic<int> specW { 0 };

    // L, R: the sound (R may be null: mono); scL / scR: the sidechain (may be null)
    void process (float* L, float* R, const float* scL, const float* scR, int n, const Transport& tp, const Settings& s,
                  const Shape* const* shapes, const Event* ev, int nev)
    {
        const double bpm = tp.has || tp.bpm > 1 ? std::max (1.0, tp.bpm) : 120.0;
        const double dBeat = bpm / 60.0 / sr;
        const double barBeats = std::max (1.0, tp.barBeats);
        const bool songClock = s.trigger == 0;
        if (s.pattern != lastParamPattern) { midiPattern = -1; lastParamPattern = s.pattern; }

        // the block's coefficients, worked out again only when what they depend on changes (short blocks stay cheap)
        if (s.clickMs != cClickMs) { cClickMs = s.clickMs; cClickA = smoothCoef (s.clickMs); }
        const double clickA = cClickA, gateA = clickA;
        for (int b = 0; b < kBands; ++b) for (int l = 0; l < kLanes; ++l)      // SMOOTH: each lag's step a sample (1: off, the curve exactly as drawn)
            if (s.smooth[b][l] != cSmooth[b][l] || bpm != cSmBpm) { cSmooth[b][l] = s.smooth[b][l]; const double pb = smoothPoleBeats (s.smooth[b][l]); smA[b][l] = pb > 1e-9 ? 1 - std::exp (-1 / (pb * samplesPerBeat (bpm))) : 1.0; }
        cSmBpm = bpm;
        const double reach = s.followReachMs * 0.001 * sr;     // samples
        const double listenRatio = 3.0 - 1.7 * std::clamp (s.followListen, 0.0, 1.0);
        bool anyBand = false; for (int b = 1; b < kBands; ++b) for (int l = 0; l < kLanes; ++l) if (s.on[b][l] && laneInBand (b, l)) anyBand = true;
        if (s.lowX != cLowX || s.highX != cHighX) { cLowX = s.lowX; cHighX = s.highX; cGx1 = std::tan (kPi * std::min (s.lowX, sr * 0.45) / sr); cGx2 = std::tan (kPi * std::min (std::max (s.highX, s.lowX * 1.5), sr * 0.45) / sr); }
        const double gx1 = cGx1, gx2 = cGx2, guardA = cGuardA, pkRel = cPkRel;
        int ei = 0;
        double pos = 0;   // the song's beats (for bars, chain and variation)
        int pat = s.pattern;
        const int scopeB = std::clamp (scopeBand.load (std::memory_order_relaxed), 0, kBands - 1), scopeLn = std::clamp (scopeLane.load (std::memory_order_relaxed), 0, kLanes - 1);

        for (int i = 0; i < n; ++i)
        {
            // ---- events: MIDI notes
            while (ei < nev && ev[ei].pos <= i)
            {
                const int note = ev[ei].note;
                if (note >= 36 && note <= 39) midiPattern = note - 36;
                if (s.trigger == 1) trigPos = 0;
                ++ei;
            }
            // ---- the clocks
            const double x0 = L[i], x1 = R ? R[i] : L[i];
            const double mono = 0.5 * (x0 + x1);
            const bool onset = inOnset.step (mono, listenRatio);
            if (onset) { sinceOnset = 0; if (s.trigger == 2) trigPos = 0; }
            if (scL != nullptr)
            {
                const double sc = 0.5 * (scL[i] + (scR ? scR[i] : scL[i]));
                scLp1 += aSc * (sc - scLp1); scLp2 += aSc * (scLp1 - scLp2);
                if (scOnset.step (scLp2 * 2, 2.2)) duckPos = 0;
            }
            if (tp.has && tp.playing) pos = tp.ppq + i * dBeat; else pos = freePos;
            freePos = (tp.has && tp.playing) ? pos + dBeat : freePos + dBeat;
            const double lanePosBase = songClock ? pos : trigPos;
            trigPos += dBeat; duckPos += dBeat; sinceOnset += 1;

            // ---- which pattern
            pat = midiPattern >= 0 ? midiPattern : s.pattern;
            if (s.chainOn && songClock && midiPattern < 0) { const long long k = (long long) std::floor (pos / (std::max (1, s.chainBars) * barBeats)); pat = s.chain[(size_t) (((k % 4) + 4) % 4)]; }
            pat = std::clamp (pat, 0, kPatterns - 1);
            const double sp = swingWarp (lanePosBase, s.swing);

            // ---- VARIATION: the last bar of every N bars
            double varPos = sp; bool dropNow = false;
            if (s.varEvery > 0 && songClock)
            {
                const long long bar = (long long) std::floor (pos / barBeats);
                if (((bar + 1) % s.varEvery) == 0)
                {
                    const double inBar = pos - bar * barBeats;
                    if (s.varMode == 0) { if (inBar >= barBeats - 1) { const double b0 = std::floor (sp); varPos = b0 + std::fmod ((sp - b0) * 2, 1.0); } }
                    else { const int k = (int) std::floor (inBar * 4); dropNow = (hash32 ((uint32_t) bar * 2654435761u + (uint32_t) k) & 0xffff) < 0.35 * 65536; }
                }
            }

            // ---- the lane values
            double v[kBands][kLanes]; double scT = -1, scLen = 1;
            for (int b = 0; b < kBands; ++b)
                for (int l = 0; l < kLanes; ++l)
                {
                    v[b][l] = 0;
                    if (! s.on[b][l] || ! laneInBand (b, l)) { smOn[b][l] = false; continue; }
                    const int slot = slotOf (pat, b, l); const Shape& sh = *shapes[slot];
                    double lp = l == Gate ? varPos : sp;
                    if (l == Duck && s.duckTrig == 1) lp = duckPos;
                    double t;
                    if (l == Duck && s.duckTrig == 1) t = std::min (lp, sh.pts.back().t);      // (one shot: it rests on its last point)
                    else if (! songClock && l != Duck) t = std::fmod (lp, sh.len);
                    else t = wrap (lp, sh.len);
                    if (b == All && l == Gate && s.follow && songClock) t = followTime (t, sh, onset, reach, dBeat);
                    v[b][l] = valueAt (sh, t, hints[slot]);
                    if (b == scopeB && l == scopeLn) { scT = t; scLen = sh.len; }
                    if (l == Gate && dropNow) v[b][l] = 0;
                    // SMOOTH: two lags in a row round every corner (a lane that just came on starts where its curve is)
                    if (! smOn[b][l]) { sm1[b][l] = sm2[b][l] = v[b][l]; smOn[b][l] = true; }
                    if (smA[b][l] < 1) { sm1[b][l] += smA[b][l] * (v[b][l] - sm1[b][l]); sm2[b][l] += smA[b][l] * (sm1[b][l] - sm2[b][l]); v[b][l] = sm2[b][l]; }
                    else sm1[b][l] = sm2[b][l] = v[b][l];
                    if (i == n - 1) { lanePos[b][l].store (t, std::memory_order_relaxed); laneVal[b][l].store ((float) v[b][l], std::memory_order_relaxed); }
                }

            // ---- the bands
            double l = x0, r = x1, remL = 0, remR = 0;
            if (anyBand)
            {
                double bl[3], br[3], lo, hi;
                xo[0].split (l, gx1, lo, hi); { double a, b; xo2[0].split (lo, gx2, a, b); bl[0] = a + b; } xo[2].split (hi, gx2, bl[1], bl[2]);
                xo[1].split (r, gx1, lo, hi); { double a, b; xo2[1].split (lo, gx2, a, b); br[0] = a + b; } xo[3].split (hi, gx2, br[1], br[2]);
                l = r = 0;
                for (int b = 1; b < kBands; ++b) { run (chains[b], b, v[b], s, bl[b - 1], br[b - 1], gateA, clickA, remL, remR); l += bl[b - 1]; r += br[b - 1]; }
            }
            // ---- the whole sound
            if (s.on[All][Time]) timeLane (l, r, v[All][Time], s.laneMix[Time], samplesPerBeat (bpm));
            run (chains[0], All, v[All], s, l, r, gateA, clickA, remL, remR);

            // ---- GHOST: what the gates took away, as a soft echo under the gaps
            if (s.ghost)
            {
                const int d = std::clamp ((int) (s.ghostBeats * samplesPerBeat (bpm)), 1, gMask - 1);
                const double eL = ghL[(size_t) ((gw - d) & gMask)], eR = ghR[(size_t) ((gw - d) & gMask)];
                ghLp += aGhost * (eL - ghLp); ghRp += aGhost * (eR - ghRp);
                ghL[(size_t) gw] = (float) (remL + s.ghostFb * ghLp); ghR[(size_t) gw] = (float) (remR + s.ghostFb * ghRp); gw = (gw + 1) & gMask;
                l += s.ghostLevel * ghLp; r += s.ghostLevel * ghRp;
                ghZeroLeft = gMask + 1;
            }
            else if (ghZeroLeft > 0) { ghL[(size_t) gw] = ghR[(size_t) gw] = 0; gw = (gw + 1) & gMask; --ghZeroLeft; ghLp *= 0.999; ghRp *= 0.999; }   // (once it is all silence, nothing to write)
            else { ghLp *= 0.999; ghRp *= 0.999; }

            // ---- LEVEL GUARD: as loud as the dry sound, never louder than its peaks
            if (s.levelGuard)
            {
                const double wet2 = 0.5 * (l * l + r * r), dry2 = 0.5 * (x0 * x0 + x1 * x1);
                msIn += guardA * (dry2 - msIn); msOut += guardA * (wet2 - msOut);
                pkIn = peakHold (std::sqrt (dry2), pkIn, pkInAge, pkRel); pkWet = peakHold (std::sqrt (wet2), pkWet, pkWetAge, pkRel);
                double want = guard;
                if (msIn > 1e-8 && msOut > 1e-10) want = std::clamp (std::sqrt (msIn / msOut), 0.25, 4.0);
                if (pkWet > 1e-6) want = std::min (want, std::max (1.0, pkIn / pkWet));
                guard += guardA * (want - guard);
                l *= guard; r *= guard;
            }
            else guard += guardA * (1 - guard);

            // ---- MIX and OUTPUT
            l = x0 + s.mix * (l - x0); r = x1 + s.mix * (r - x1);
            l *= s.outGain; r *= s.outGain;
            L[i] = (float) l; if (R) R[i] = (float) r;
            {   // the scope and the spectrum feed
                if (scT < 0) { const Shape& sh = *shapes[slotOf (pat, scopeB, scopeLn)]; scLen = sh.len; scT = wrap (sp, sh.len); }   // (a lane that is off: where it would be)
                const int bin = std::clamp ((int) (scT / std::max (1e-9, scLen) * kScopeBins), 0, kScopeBins - 1);
                if (bin != scBin)
                {   if (scBin >= 0) { scopeInLo[scBin].store (scInLo, std::memory_order_relaxed); scopeInHi[scBin].store (scInHi, std::memory_order_relaxed);
                                      scopeOutLo[scBin].store (scOutLo, std::memory_order_relaxed); scopeOutHi[scBin].store (scOutHi, std::memory_order_relaxed); }
                    scBin = bin; scInLo = scOutLo = 1e9f; scInHi = scOutHi = -1e9f; }
                const float mi = (float) mono, mo = (float) (0.5 * (l + r));
                scInLo = std::min (scInLo, mi); scInHi = std::max (scInHi, mi); scOutLo = std::min (scOutLo, mo); scOutHi = std::max (scOutHi, mo);
                const int w = specW.load (std::memory_order_relaxed); specIn[w] = mi; specOut[w] = mo; specW.store ((w + 1) & (kSpecN - 1), std::memory_order_relaxed);
            }
            pkOutL = std::max (pkOutL * 0.9995, std::abs (l)); pkOutR = std::max (pkOutR * 0.9995, std::abs (r));
            if (i == n - 1) songBeats.store (pos, std::memory_order_relaxed);
        }
        playingPattern.store (pat); peakL.store ((float) pkOutL); peakR.store ((float) pkOutR); guardDb.store ((float) (20 * std::log10 (std::max (1e-6, guard))));
        if (s.midiLane >= 0 && s.midiLane < kLanes) midiValue.store (std::clamp ((int) std::lround (laneVal[All][s.midiLane].load() * 127), 0, 127)); else midiValue.store (-1);
    }

private:
    double peakHold (double x, double pk, int& age, double rel) const { if (x >= pk) { age = 0; return x; } if (++age < (int) sr) return pk; return std::max (x, pk * rel); }   // (held for a second)
    double smoothCoef (double ms) const { return ms <= 0.001 ? 1.0 : 1 - std::exp (-1 / (ms * 0.001 * sr / 2.5)); }

    // swing: every second 16th later by up to half a 16th
    static double swingWarp (double p, double swing)
    {
        if (swing <= 0) return p;
        const double e = std::floor (p * 2) / 2, f = p - e, sw = std::clamp (swing, 0.0, 1.0) * 0.125;     // within the eighth (0..0.5)
        const double m = 0.25 + sw;
        const double q = f < m ? f * 0.25 / m : 0.25 + (f - m) * 0.25 / (0.5 - m);
        return e + q;
    }

    // one band's (or the whole sound's) lanes
    void run (Chain& c, int band, const double* v, const Settings& s, double& l, double& r, double gateA, double clickA, double& remL, double& remR)
    {
        const bool* on = s.on[band];
        if (on[Crush])
        {
            const double amt = v[Crush] * s.laneMix[Crush];
            const double step = std::min (1.0, s.crushRate / sr);
            c.holdPh += step;
            const double drive = 1 + 9 * s.crushDrive, q = (double) (1 << (std::clamp (s.crushBits, 2, 16) - 1));
            if (std::abs (drive - c.crushDrive) > 1e-12) { c.crushDrive = drive; c.crushNorm = 1 / std::tanh (drive); }
            const double norm = c.crushNorm;
            if (c.holdPh >= 1) { c.holdPh -= 1; c.holdL = std::round (std::tanh (drive * l) * norm * q) / q; c.holdR = std::round (std::tanh (drive * r) * norm * q) / q; }
            l += amt * (c.holdL - l); r += amt * (c.holdR - r);
        }
        if (on[Filter])
        {
            const double lo = std::clamp (s.filterLo, 20.0, sr * 0.45), hi = std::clamp (s.filterHi, 20.0, sr * 0.45);      // (LOW above HIGH: the curve sweeps the other way)
            const double fv = std::clamp (v[Filter], 0.0, 1.0);
            if (std::abs (lo - c.wantLo) > 1e-9 || std::abs (hi - c.wantHi) > 1e-9) { c.wantLo = lo; c.wantHi = hi; c.wantLog = std::log (hi / lo); c.wantV = -1; }
            if (std::abs (fv - c.wantV) > 1e-5) { c.wantV = fv; c.want = lo * std::exp (fv * c.wantLog); }   // (1e-5 of the sweep: under 0.01 %)
            const double want = c.want;
            if (c.fc < 0) c.fc = want;
            c.fc += aFc * (want - c.fc);
            if (std::abs (c.fc - c.gFc) > 1e-5 * c.fc) { c.gFc = c.fc; c.g = std::tan (kPi * c.fc / sr); }                                                      // (a cutoff 0.001 % off)
            const double g = c.g, k1 = 2 - 1.9 * std::clamp (s.filterRes, 0.0, 1.0), k2 = 1.41421356;
            const int mode = std::clamp (s.filterType, 0, 2);
            const double fl = c.fL[1].run (c.fL[0].run (l, g, k1, mode), g, k2, mode), fr = c.fR[1].run (c.fR[0].run (r, g, k1, mode), g, k2, mode);
            l += s.laneMix[Filter] * (fl - l); r += s.laneMix[Filter] * (fr - r);
        }
        if (on[Gate] || on[Duck])
        {
            double gt = 1, dt = 1;
            if (on[Gate]) gt = 1 - s.laneMix[Gate] * s.gateDepth * (1 - std::clamp (v[Gate], 0.0, 1.0));
            if (on[Duck])
            {
                const double dv = std::clamp (v[Duck], 0.0, 1.0);
                if (std::abs (dv - c.duckV) > 1e-5 || std::abs (s.duckDepthDb - c.duckDb) > 1e-9) { c.duckV = dv; c.duckDb = s.duckDepthDb; c.duckGain = std::exp (s.duckDepthDb * (1 - dv) * 0.11512925464970229); }   // (10^(dB/20))
                dt = 1 - s.laneMix[Duck] * (1 - c.duckGain);
            }
            c.g1 += gateA * (gt - c.g1); c.g2 += gateA * (c.g1 - c.g2);
            c.d1 += clickA * (dt - c.d1); c.d2 += clickA * (c.d1 - c.d2);
            const double g = c.g2 * c.d2;
            if (on[Gate]) { remL += l * (1 - c.g2); remR += r * (1 - c.g2); }
            l *= g; r *= g;
        }
        if (on[Width])
        {
            c.wv += clickA * (v[Width] - c.wv);
            const double x = 2 * c.wv - 1;   // -1..1
            const double mid = 0.5 * (l + r); double side = 0.5 * (l - r);
            double sg = 1, pan = 0;
            if (s.widthMode != 1) sg = std::max (0.0, 1 + x * s.widthAmt);
            if (s.widthMode != 0) pan = std::clamp (x * s.panAmt, -1.0, 1.0);
            double sideOut = side * sg;
            if (s.lowsMono) { c.sLp1 += aSide * (side - c.sLp1); c.sLp2 += aSide * (c.sLp1 - c.sLp2); sideOut -= c.sLp2 * sg; }
            double nl = mid + sideOut, nr = mid - sideOut;
            nl *= std::min (1.0, 1 - pan); nr *= std::min (1.0, 1 + pan);
            const double m = s.laneMix[Width]; l += m * (nl - l); r += m * (nr - r);
        }
    }

    // ---- TIME: 0.5 plays on; above, it repeats a slice (1/4 .. 1/64); below, it slows down (0: stopped)
    struct Reader { int mode = 0; long long start = 0; int len = 0; long long r = 0; double fpos = 0, speed = 1; };
    void timeLane (double& l, double& r, double v, double mix, double spb)
    {
        timeL[(size_t) tw] = (float) l; timeR[(size_t) tw] = (float) r;
        int mode = 0, len = 0; double speed = 1;
        if (v > 0.58) { mode = 1; static const double beats[] = { 1, 0.5, 0.25, 0.125, 0.0625 }; const int k = std::clamp ((int) ((v - 0.58) / 0.084), 0, 4); len = std::max (16, (int) (beats[k] * spb)); len = std::min (len, tMask / 2); }
        else if (v < 0.42) { mode = 2; speed = std::max (0.0, v / 0.42); }
        if (mode != cur.mode || (mode == 1 && len != cur.len))
        {
            prev = cur; cur = Reader {}; cur.mode = mode; cur.len = len; cur.start = tw; cur.fpos = (double) tw; cur.speed = mode == 2 ? 1.0 : speed;
            xf = xfLen = std::max (1, (int) (0.004 * sr));
        }
        if (cur.mode == 2) cur.speed += 0.0015 * (speed - cur.speed);
        double ol, orr; render (cur, ol, orr);
        if (xf > 0) { double pl, pr; render (prev, pl, pr); const double w = (double) xf / xfLen; ol = ol * (1 - w) + pl * w; orr = orr * (1 - w) + pr * w; --xf; }
        l += mix * (ol - l); r += mix * (orr - r);
        tw = (tw + 1) & tMask;
    }
    void render (Reader& rd, double& ol, double& orr)
    {
        if (rd.mode == 0) { ol = timeL[(size_t) tw]; orr = timeR[(size_t) tw]; return; }
        if (rd.mode == 1) { const long long k = (rd.start + (rd.r % std::max (1, rd.len))) & tMask; ++rd.r; ol = timeL[(size_t) k]; orr = timeR[(size_t) k]; return; }
        rd.fpos += rd.speed;
        const long long behind = ((long long) tw - (long long) std::floor (rd.fpos)) & tMask;
        if (behind > tMask - 8) rd.fpos = (double) tw;    // (never ahead of the sound)
        const double f = rd.fpos - std::floor (rd.fpos); const long long a = (long long) std::floor (rd.fpos) & tMask, b = (a + 1) & tMask;
        ol = timeL[(size_t) a] + f * (timeL[(size_t) b] - timeL[(size_t) a]); orr = timeR[(size_t) a] + f * (timeR[(size_t) b] - timeR[(size_t) a]);
    }

    // ---- FOLLOW THE NOTES: a gate step waits (up to REACH) for a note that is late, or opens early for one that is early.
    // Only while notes have been heard in the last 4 beats; otherwise the gate plays on the grid.
    double followTime (double tg, const Shape& sh, bool onset, double reach, double dBeat)
    {
        const double len = sh.len, reachBeats = reach * dBeat;
        const bool active = sinceOnset * dBeat < 4.0;
        double te = wrap (tg - followOff, len);
        if (waiting)
        {
            waitFor += 1;
            if (onset || waitFor >= reach || ! active) { waiting = false; followOff = tg - waitEdge; te = waitEdge; }
            else return std::max (0.0, waitEdge - 1e-7);
        }
        else if (onset && active && ! sh.rises.empty())
        {
            // an edge just ahead: open now
            for (double e : sh.rises)
            {
                double d = e - te; if (d < 0) d += len;
                if (d > 0 && d <= reachBeats) { followOff -= d; te = wrap (tg - followOff, len); earlyEdge = e; break; }
            }
        }
        if (! waiting && teLast >= 0 && active && ! sh.rises.empty())
        {
            for (double e : sh.rises)
            {
                const bool crossed = teLast <= te ? (e > teLast && e <= te) : (e > teLast || e <= te);
                if (! crossed) continue;
                if (std::abs (e - earlyEdge) < 1e-12) { earlyEdge = -1; continue; }
                if (onset) continue;                                            // the note is right on it
                // a step waits for its note, but never more than REACH behind the grid: what the lane already lags counts as waited
                double lag = tg - e; if (lag > len * 0.5) lag -= len; if (lag < -len * 0.5) lag += len;
                const double waited = std::max (0.0, lag / dBeat);
                if (waited >= reach) { followOff = 0; te = wrap (tg, len); teLast = te; return te; }   // (already REACH late: back on the grid)
                waiting = true; waitFor = waited; waitEdge = e; followOff = 0;
                teLast = e; return std::max (0.0, e - 1e-7);      // (from the edge it waits on: te had run past it, and a later te under that read as a wrap to the start)      // (from the edge it waits on: te had run past it, and a later te under that read as a wrap to the start)
            }
        }
        if (! active) followOff = 0;
        teLast = te;
        return te;
    }

    double sr = 48000;
    double aSc = 0, aGhost = 0, aSide = 0, aFc = 0;      // one-pole steps at this sample rate
    Chain chains[kBands];
    double smA[kBands][kLanes] {}, cSmooth[kBands][kLanes] {}, cSmBpm = -1, cClickMs = -1, cClickA = 1, cLowX = -1, cHighX = -1, cGx1 = 0, cGx2 = 0, cGuardA = 0, cPkRel = 0;   // the block's coefficients, kept
    int scBin = -1; float scInLo = 0, scInHi = 0, scOutLo = 0, scOutHi = 0;   // the scope's slice being filled
    Lr4 xo[4], xo2[2];
    std::vector<float> timeL, timeR; int tMask = 0, tw = 0; Reader cur, prev; int xf = 0, xfLen = 1;
    std::vector<float> ghL, ghR; int gMask = 0, gw = 0, ghZeroLeft = 0; double ghLp = 0, ghRp = 0;
    Onset inOnset, scOnset; double scLp1 = 0, scLp2 = 0;
    double freePos = 0, trigPos = 0, duckPos = 1e9, sinceOnset = 1e9;
    int midiPattern = -1, lastParamPattern = -1;
    double msIn = 0, msOut = 0, pkIn = 0, pkWet = 0, guard = 1, pkOutL = 0, pkOutR = 0; int pkInAge = 0, pkWetAge = 0;
    bool waiting = false; double followOff = 0, earlyEdge = -1, teLast = -1, waitFor = 0, waitEdge = 0;
    int hints[kSlots] {};
    double sm1[kBands][kLanes] {}, sm2[kBands][kLanes] {}; bool smOn[kBands][kLanes] {};   // SMOOTH's two lags
};
} // namespace ag
