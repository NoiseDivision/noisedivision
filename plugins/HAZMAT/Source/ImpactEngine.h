#pragma once
// HAZMAT engine: drum punch, crisp top end, glue, darkness, and a parallel comp + dirt section.
// Everything here is zero latency: IIR filters, envelope followers and memoryless shapers only.
//
// CORE
//   BUS mode : the drums are split in three (LR4 crossovers at 150 Hz and 4.5 kHz; the bands sum back flat).
//              Each band has its own transient detector, tuned for the drum that lives there:
//                low  = kick  : PUNCH (FAT) x KICK balance
//                mid  = snare : PUNCH (FAT, lighter) x SNARE balance
//                high = hats  : CRISP  x HATS balance
//              CRISP also adds an exciter (new harmonics above ~5 kHz), mostly on the hits.
//   drum modes (KICK SNARE HATS TOMS): one full-band detector tuned for that drum.
//                PUNCH   : FAT on the low end (below ~2.5 x BODY Hz)
//                CRISP   : the hit's top end from CLICK Hz up, boosted and excited on the hit
//                TAIL    : level of the part after the hit (sustain), + or -
//   FAT (PUNCH): the low end held up and saturated, the Sausage Fattener kind but kept to the lows. Per band: a
//              compressor whose threshold follows the band's own hit peak (so it acts the same at any level) and
//              lifts the body and tail back to the peak, then a tanh saturator scaled to the same peak (low
//              harmonics, peaks kept). The top band is never touched.
//   GLUE     : a gentle bus compressor (2:1 to 4:1, 10 ms / 150 ms), with half of its gain reduction made up
//   DARKNESS : a tilt; + darker (high shelf down, a touch of low end up), - brighter
// PARALLEL (fed from the core's output, added back on top of it)
//   COMP  : feed-forward peak compressor (THRESH RATIO ATTACK RELEASE), auto make-up
//   DIRT  : TAPE TUBE FUZZ CRUSH, DRIVE, TONE (tilt), auto gain so DRIVE changes the colour, not the level
//   ORDER : COMP > DIRT, DIRT > COMP, or SPLIT (both side by side)
//   HP / LP on the return, then BLEND (0..100 % = up to 0 dB of the parallel signal added)
// OUTPUT
//   LEVEL MATCH: the wet output follows the input's loudness (slow), so you hear the shape, not "louder"
//   MIX (the dry is run through the same crossovers, so mixing never combs), OUTPUT, CLIP at -0.1 dBFS
//   DELTA: hear only what HAZMAT changes (wet - dry)
#include <cmath>
#include <algorithm>
#include <array>
#include <atomic>
#include <vector>
#include <memory>
#include <juce_dsp/juce_dsp.h>

namespace imp
{
constexpr double kPi = 3.14159265358979323846;
inline double dbToGain (double d) { return std::pow (10.0, d / 20.0); }
inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1e-9)); }

enum Mode { modeBus = 0, modeKick, modeSnare, modeHats, modeToms };
enum Order { orderSplit = 0, orderCompDirt, orderDirtComp };     // SPLIT = side by side
enum Dirt { dirtTape = 0, dirtTube, dirtFuzz, dirtCrush };
enum Clip { clipSoft = 0, clipHard, clipPunch };

struct Settings
{
    int mode = modeBus;
    double punchDb = 0, crispDb = 0, glue = 0, dark = 0;            // dark -1..1
    double balKick = 0, balSnare = 0, balHats = 0;                   // -1..1
    double bodyHz = 60, clickHz = 3500, tailDb = 0;
    double cThresh = -18, cRatio = 4, cAttackMs = 3, cReleaseMs = 80;
    int order = orderSplit, dirt = dirtTube;
    double driveDb = 12, tone = 0, hpHz = 80, lpHz = 16000, compBlend = 0, dirtBlend = 0;   // each return's level, 0..1
    int clip = clipSoft;
    double mix = 1, outDb = 0;
    bool levelMatch = false, delta = false;
    // KIT MAP
    double xoLow = 150, xoHigh = 4500;            // BUS band splits (moved by a scan)
    struct Part { double hz = 1000, q = 1, db = 0; int drum = 0; };
    int numParts = 0;
    Part parts[12];
    // snare hits: accents, ghosts, rims
    double ghostDb = 0, ghostPunch = 1, ghostThrDb = 12, rimSense = 0.5;
    // LEVELS: each drum's loudness while it hits (dB): kick, snare, hats, rim, (ghost = ghostDb), toms
    double drumDb[6] {};
    // per drum ATTACK (the front of each hit) and SUSTAIN (its ring), dB, + or -
    double atkDb[6] {}, susDb[6] {};
    // BOOM: a tuned low resonator that rings under the kick
    double boom = 0, boomHz = 50, boomDecayMs = 300;
    // DIRT oversampling: 0 off, 1 = 2x, 2 = 4x (adds latency; everything else is delayed to match)
    int dirtOs = 0;
    // AIR: a dynamic top-end lift. Two high bands are added on top; each has its own compressor, so quiet tails and
    // dull hits get the most air and already-bright peaks the least (it never just turns the hiss up)
    double air = 0;                               // 0..1
    int listen = -1;                              // >= 0: play only this part's band (tuning it)
};

// ---------------------------------------------------------------- filters
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void setCoefs (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void lowpass (double fs, double f, double q = 0.70710678)
    {
        const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double fs, double f, double q = 0.70710678)
    {
        const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void bandpass (double fs, double f, double q)   // 0 dB peak
    {
        const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    void shelf (bool high, double fs, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
        if (high) setCoefs (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                            (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        else      setCoefs (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                            (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
};

// Linkwitz-Riley 4th order: two Butterworth stages; LP + HP sums to an allpass
struct LR4
{
    Biquad l1, l2, h1, h2;
    void set (double fs, double f) { l1.lowpass (fs, f); l2 = l1; h1.highpass (fs, f); h2 = h1; l2.reset(); h2.reset(); }
    void setKeep (double fs, double f) { auto s1 = l1, s2 = l2, s3 = h1, s4 = h2; set (fs, f); l1.z1 = s1.z1; l1.z2 = s1.z2; l2.z1 = s2.z1; l2.z2 = s2.z2; h1.z1 = s3.z1; h1.z2 = s3.z2; h2.z1 = s4.z1; h2.z2 = s4.z2; }
    inline void split (double x, double& lo, double& hi) { lo = l2.process (l1.process (x)); hi = h2.process (h1.process (x)); }
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
};

// One transient detector: attack (fast vs slow attack, same release) and tail (long vs short release)
struct Detector
{
    double eF = 0, eS = 0, eL = 0, eSh = 0;
    double aF = 0, aS = 0, r = 0, rL = 0, rSh = 0, gate = 1e-4;
    double att = 0, sus = 0;
    int refractory = 0; bool armed = true;

    void tune (double fs, double fastMs, double slowMs, double relMs, double tailMs)
    {
        auto c = [fs] (double ms) { return std::exp (-1.0 / (std::max (ms, 0.01) * 1e-3 * fs)); };
        aF = c (fastMs); aS = c (slowMs); r = c (relMs); rL = c (tailMs); rSh = c (relMs * 0.35);
    }
    void reset() { eF = eS = eL = eSh = 0; att = sus = 0; refractory = 0; armed = true; }

    // returns true at the start of a new hit
    inline bool process (double x)
    {
        x = std::abs (x);
        eF = x > eF ? aF * eF + (1 - aF) * x : r * eF + (1 - r) * x;
        eS = eF > eS ? aS * eS + (1 - aS) * eF : r * eS + (1 - r) * eF;   // the slow one follows the fast one
        eL = x > eL ? aF * eL + (1 - aF) * x : rL * eL + (1 - rL) * x;
        eSh = x > eSh ? aF * eSh + (1 - aF) * x : rSh * eSh + (1 - rSh) * x;
        const double lvl = std::max (eF, gate);
        att = std::clamp ((gainToDb (lvl) - gainToDb (std::max (eS, gate))) / 6.0, 0.0, 1.0);
        att = att * std::sqrt (att);
        sus = eL > gate * 3 ? std::clamp ((gainToDb (std::max (eL, gate)) - gainToDb (std::max (eSh, gate))) / 12.0, 0.0, 1.0) : 0.0;
        if (eF < gate * 2) { att = 0; }
        bool hit = false;
        if (refractory > 0) --refractory;
        if (armed && att > 0.55 && refractory == 0) { hit = true; armed = false; refractory = 1; }
        if (! armed && att < 0.2) armed = true;
        return hit;
    }
};

// FAT: hold the band up to its own hit peak and saturate it there (stereo linked). amount 0..1 (1 = about the Sausage Fattener at 50 %)
struct Fatten
{
    double env = 0, P = 1e-5, aE = 0.98, rE = 0.999, rP = 0.9999;
    void prepare (double fs) { aE = std::exp (-1.0 / (0.001 * fs)); rE = std::exp (-1.0 / (0.060 * fs)); rP = std::exp (-1.0 / (1.5 * fs)); reset(); }
    void reset() { env = 0; P = 1e-5; }
    // v: the band, both sides, in place. Returns the lift on this sample (dB), for the meter
    inline double process (double* v, int nc, double amount)
    {
        const double a = nc > 1 ? std::max (std::abs (v[0]), std::abs (v[1])) : std::abs (v[0]);
        P = a > P ? a : std::max (rP * P, 1e-5);                       // the hit's peak, slowly let go
        env = a > env ? aE * env + (1 - aE) * a : rE * env + (1 - rE) * a;
        if (amount < 1e-4) return 0;
        const double T = 16.0 * amount, R = 1.0 + 2.0 * amount, mk = T * (1.0 - 1.0 / R), d = 2.5 * amount, td = std::tanh (d);
        const double rel = gainToDb (std::max (env, 1e-9) / P);         // 0 at the peak, negative below it
        const double over = rel + T;
        const double gDb = mk - (over > 0 ? over * (1.0 - 1.0 / R) : 0.0);
        const double w = std::clamp ((rel + 66.0) / 12.0, 0.0, 1.0);    // deep below the hits (silence, noise): left alone
        const double g = dbToGain (gDb) / P;
        for (int c = 0; c < nc; ++c) { const double y = P * std::tanh (d * v[c] * g) / td; v[c] += w * (y - v[c]); }
        const double u = std::min (1.0, std::max (env, 1e-9) / P * dbToGain (gDb));
        return w * (gDb + gainToDb ((std::tanh (d * u) / td) / u));
    }
};

// smooth one-pole for gains
struct Smooth { double v = 0, a = 0.99; void set (double fs, double ms) { a = std::exp (-1.0 / (ms * 1e-3 * fs)); } inline double run (double t) { v = a * v + (1 - a) * t; return v; } };

// ---------------------------------------------------------------- the engine
class Engine
{
public:
    // what the UI shows
    struct Readout
    {
        std::atomic<float> inPeakL { 0 }, inPeakR { 0 }, outPeakL { 0 }, outPeakR { 0 };
        std::atomic<float> compGrDb { 0 }, glueGrDb { 0 }, peakGainDb { 0 }, topDb { 0 }, crestDb { 0 };
        std::atomic<float> clipDb { 0 };          // how much CLIP takes off the peaks (held, then falls)
    };
    // the scrolling display: one column per ~9 ms
    static constexpr int kCols = 256;
    struct Column { float in = 0, out = 0, clip = 0; int hit = 0; };     // clip: dB the clipper took off in this column     // hit: 0 none, 1 K, 2 S, 3 H, 4 T, 5 R (rim), 6 g (ghost)
    std::array<Column, kCols> cols {};
    std::atomic<int> colWrite { 0 };
    Readout readout;

    // for the SCAN: the input (mono) and where the hits were. Read on the message thread.
    static constexpr int kRing = 1 << 17;
    std::vector<float> ring = std::vector<float> ((size_t) kRing, 0.f);
    std::atomic<long long> ringWrite { 0 };
    struct HitEv { long long pos = 0; int lane = 0; bool strong = true; };
    static constexpr int kHitQ = 512;
    std::array<HitEv, kHitQ> hitQ {};
    std::atomic<int> hitWrite { 0 };
    double sampleRate() const { return fs; }

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = sampleRate;
        using OS = juce::dsp::Oversampling<float>;
        for (int k = 0; k < 2; ++k)
        {
            os[k] = std::make_unique<OS> (2, k + 1, OS::filterHalfBandFIREquiripple, true, true);
            os[k]->initProcessing ((size_t) kChunk);
            os[k]->reset();
            osLatency[k] = (int) std::lround (os[k]->getLatencyInSamples());
        }
        for (auto& d : dly) d.reset();
        lastOs = -1;
        boomRes.reset(); boomState = 0;
        for (auto& c : ch) c = Chan {};
        airEnvH = airEnvM = 0;
        airAtt = std::exp (-1.0 / (0.001 * fs)); airRel = std::exp (-1.0 / (0.040 * fs));
        for (auto& d : det) d.reset();
        for (auto& f : fat) f.prepare (fs);
        tuneDetectors (modeBus);
        lastMode = -1;
        colLen = std::max (1, (int) std::lround (fs * 0.009));
        colCount = 0; colIn = colOut = 0; colHit = 0;
        glueEnv = compEnv = 0;
        lmIn = lmOut = 1e-6; lmGain = 1;
        dirtIn = dirtOut = 1e-6; dirtGain = 1;
        for (auto& s : gSm) s.set (fs, 0.15);
        peakHold = 0; topHold = 0; crestIn = crestOut = 0; crestInRms = crestOutRms = 1e-9; crestN = 0;
        for (auto& c : ch) c.holdN = 0;
        holdSample[0] = holdSample[1] = 0;
        setFilters (Settings {}, true);
        for (auto& a : act) a = 0;
        for (auto& a : actT) a = 0;
        actAtt = std::exp (-1.0 / (0.001 * fs));
        for (auto& b : bandMax) b = 0;
        sf.body.bandpass (fs, 200, 1.0); sf.knock.bandpass (fs, 650, 1.5); sf.ring.bandpass (fs, 1700, 2.0); sf.wires.highpass (fs, 5000);
        snWin = std::max (16, (int) std::lround (0.004 * fs)); snEarly = std::max (4, (int) std::lround (0.0015 * fs)); snPending = 0; snRef = 0; snKind = 1;
        snRefRel = std::exp (-1.0 / (6.0 * fs));
        gpSm.set (fs, 1.0); gpSm.v = 1;
        actFall = std::exp (-1.0 / (0.004 * fs));
        bandMaxRel = std::exp (-1.0 / (8.0 * fs));
    }

    int latency() const { return curOs > 0 ? osLatency[curOs - 1] : 0; }
    int latencyFor (int o) const { return o > 0 ? osLatency[std::clamp (o, 1, 2) - 1] : 0; }

    void process (float* const* io, int numCh, int n, const Settings& s)
    {
        const int nc = std::min (numCh, 2);
        if (nc <= 0 || n <= 0) return;
        if (s.mode != lastMode) { tuneDetectors (s.mode); lastMode = s.mode; for (auto& f : fat) f.reset(); }
        curOs = std::clamp (s.dirtOs, 0, 2);
        if (curOs != lastOs)
        {
            lastOs = curOs;
            const int L = latency();
            for (auto& d : dly) d.setDelay (L);
            if (curOs > 0) os[curOs - 1]->reset();
            haveLast = false;                     // the dirt's filters run at the new rate
        }
        setFilters (s, false);
        float inPk[2] = { 0, 0 }, outPk[2] = { 0, 0 };
        Acc acc;
        blockClip = 0;
        for (int i0 = 0; i0 < n; i0 += kChunk)
            processChunk (io, nc, i0, std::min (kChunk, n - i0), s, inPk, outPk, acc);

        auto pk = [] (std::atomic<float>& a, float v) { a.store (std::max (v, a.load() * 0.8f)); };
        pk (readout.inPeakL, inPk[0]); pk (readout.inPeakR, nc > 1 ? inPk[1] : inPk[0]);
        pk (readout.outPeakL, outPk[0]); pk (readout.outPeakR, outPk[1]);
        readout.compGrDb.store (acc.parOn ? (float) (acc.grSum / n) : 0.f);
        readout.glueGrDb.store ((float) (acc.ggSum / n));
        peakHold = std::max (acc.maxGain, peakHold * 0.995); topHold = std::max (acc.maxTop, topHold * 0.995);
        readout.peakGainDb.store ((float) peakHold);
        readout.topDb.store ((float) topHold);
        clipHold = blockClip > 0 ? std::max ((double) blockClip, clipHold) : clipHold * std::pow (0.5, n / (0.25 * fs));   // halves every 250 ms
        if (clipHold < 0.01) clipHold = 0;
        readout.clipDb.store ((float) clipHold);
    }

private:
    float colClip = 0, blockClip = 0; double clipHold = 0;
    struct Acc { double maxGain = 0, maxTop = 0, grSum = 0, ggSum = 0; bool parOn = false; };
    static constexpr int kChunk = 256;
    double bCore[2][kChunk] {}, bDry[2][kChunk] {}, bLis[2][kChunk] {}, bIn[2][kChunk] {}, bA[2][kChunk] {}, bB[2][kChunk] {}, bPar[2][kChunk] {};
    int bHit[kChunk] {};
    float osBuf[2][kChunk] {};

    void processChunk (float* const* io, int nc, int i0, int m, const Settings& s, float* inPk, float* outPk, Acc& acc)
    {
        const bool bus = s.mode == modeBus;
        const double wK = 1 + s.balKick, wS = 1 + s.balSnare, wH = 1 + s.balHats;
        const double punch = s.punchDb, crisp = s.crispDb;
        const double exAmt = crisp / 12.0;
        const double gThr = -4 - 22 * s.glue, gRatio = 2 + 2 * s.glue, gKnee = 6;
        const double gAtt = std::exp (-1.0 / (0.010 * fs)), gRel = std::exp (-1.0 / (0.150 * fs));
        const double cBlend = s.compBlend, dBlend = s.dirtBlend;
        const bool parOn = cBlend > 0.0005 || dBlend > 0.0005;
        acc.parOn = parOn;
        double& maxGain = acc.maxGain; double& maxTop = acc.maxTop; double& ggSum = acc.ggSum;

        // ---- pass A: detection, the core, KIT MAP parts, glue, darkness, BOOM
        for (int i = 0; i < m; ++i)
        {
            double x[2] = { io[0][i0 + i], nc > 1 ? io[1][i0 + i] : io[0][i0 + i] };
            {
                const long long w = ringWrite.load (std::memory_order_relaxed);
                ring[(size_t) (w & (kRing - 1))] = (float) (0.5 * (x[0] + x[1]));
                ringWrite.store (w + 1, std::memory_order_release);
            }
            inPk[0] = std::max (inPk[0], (float) std::abs (x[0])); inPk[1] = std::max (inPk[1], (float) std::abs (x[1]));

            double core[2], dryA[2];
            int hit = 0;
            const double mono = 0.5 * (x[0] + x[nc - 1]);
            if (bus)
            {
                double lo[2], mid[2], hi[2];
                for (int c = 0; c < nc; ++c)
                {
                    auto& C = ch[c];
                    double l, r, m, h, la, lb;
                    C.x1.split (x[c], l, r);
                    C.x2.split (r, m, h);
                    C.ap.split (l, la, lb); lo[c] = la + lb;              // low band through the 4.5 kHz allpass, to line up
                    mid[c] = m; hi[c] = h;
                    dryA[c] = lo[c] + m + h;
                }
                const double dl = nc > 1 ? std::max (std::abs (lo[0]), std::abs (lo[1])) : std::abs (lo[0]);
                const double dm = nc > 1 ? std::max (std::abs (mid[0]), std::abs (mid[1])) : std::abs (mid[0]);
                const double dh = nc > 1 ? std::max (std::abs (hi[0]), std::abs (hi[1])) : std::abs (hi[0]);
                const bool hk = det[0].process (dl), hs = det[1].process (dm), hh = det[2].process (dh);
                if (hk) startHit (0, dl); if (hs) snareOnset (dm); if (hh) startHit (2, dh);
                trackHit (0, dl); trackHit (2, dh);
                snareTrack (mono, dm, dl, s, hit);
                for (int l = 0; l < 3; ++l) bandMax[l] *= bandMaxRel;
                // per drum ATTACK / SUSTAIN: the kick in the low band, the snare family in the mids (and its wires up top), hats up top
                const double kOn = std::sqrt (act[0]);
                const double sw1 = act[1], sw3 = act[3], sw4 = act[4], swSum = std::max (1e-3, sw1 + sw3 + sw4);
                const double snOn = std::sqrt (std::min (1.0, swSum));
                const double snAtk = (s.atkDb[1] * sw1 + s.atkDb[3] * sw3 + s.atkDb[4] * sw4) / swSum * snOn;
                const double snSus = (s.susDb[1] * sw1 + s.susDb[3] * sw3 + s.susDb[4] * sw4) / swSum * snOn;
                const double hOn = std::sqrt (act[2]);
                const double gl = gSm[0].run ((s.atkDb[0] * det[0].att + s.susDb[0] * det[0].sus) * kOn);
                const double gm = gSm[1].run (snAtk * det[1].att + snSus * det[1].sus);
                // FAT: the kick's band in full, the snare's band lighter (ghosts by GHOST PUNCH); the top band never
                const double fatK = std::min (1.0, punch / 12.0 * wK), fatS = std::min (1.0, 0.4 * punch / 12.0 * wS * gpSm.run (snKind == 4 ? s.ghostPunch : 1.0));
                const double liftK = fat[0].process (lo, nc, fatK), liftS = fat[1].process (mid, nc, fatS);
                maxGain = std::max (maxGain, std::max (liftK, liftS));
                // LEVELS: each drum's level while it hits, in the band it lives in (the snare's wires reach into the top band)
                const double snFam = s.drumDb[1] * act[1] + s.drumDb[3] * act[3] + s.ghostDb * act[4];
                const double gLo = dbToGain (s.drumDb[0] * act[0]), gMid = dbToGain (snFam), gHi = dbToGain (s.drumDb[2] * act[2] + 0.7 * snFam);
                const double gh = gSm[2].run (crisp * wH * std::max (det[2].att, 0.6 * det[1].att)
                                              + (s.atkDb[2] * det[2].att + s.susDb[2] * det[2].sus) * hOn + 0.6 * (snAtk * det[1].att + snSus * det[1].sus));
                const double Gl = dbToGain (gl), Gm = dbToGain (gm), Gh = dbToGain (gh);
                maxGain = std::max (maxGain, std::max (gl, gm)); maxTop = std::max (maxTop, gh);
                const double exOn = 0.35 + 0.65 * std::max (det[1].att, det[2].att);
                for (int c = 0; c < nc; ++c)
                {
                    auto& C = ch[c];
                    // exciter: harmonics of the upper mids/highs, only the new part above ~5 kHz is kept
                    double e = C.exHp1.process (mid[c] + hi[c]);
                    e = std::tanh (e * 4.0) * 0.25;
                    e = C.exHp2.process (e);
                    core[c] = lo[c] * Gl * gLo + mid[c] * Gm * gMid + (hi[c] * Gh + e * exAmt * exOn * wH * 2.2) * gHi;
                }
            }
            else
            {
                const double dx = nc > 1 ? std::max (std::abs (x[0]), std::abs (x[1])) : std::abs (x[0]);
                // the detector listens to the drum's own range
                double dd = 0;
                for (int c = 0; c < nc; ++c) dd = std::max (dd, std::abs (ch[c].detF.process (x[c])));
                (void) dx;
                const bool snareMode = s.mode == modeSnare;
                if (det[0].process (dd))
                {
                    if (snareMode) snareOnset (dd);
                    else { startHit (s.mode == modeKick ? 0 : s.mode == modeHats ? 2 : 5, dd); }
                }
                if (! snareMode) trackHit (s.mode == modeKick ? 0 : s.mode == modeHats ? 2 : 5, dd);
                if (snareMode) snareTrack (mono, dd, 0.0, s, hit);
                bandMax[0] *= bandMaxRel;
                const double a = det[0].att, su = det[0].sus;
                const double gp = snareMode ? gpSm.run (snKind == 4 ? s.ghostPunch : 1.0) : 1.0;
                double lvl = 0;
                if (snareMode) lvl = s.drumDb[1] * act[1] + s.drumDb[3] * act[3] + s.ghostDb * act[4];
                else if (s.mode == modeKick) lvl = s.drumDb[0] * act[0];
                else if (s.mode == modeHats) lvl = s.drumDb[2] * act[2];
                else lvl = s.drumDb[5] * act[5];
                double atk = 0, sus = 0;
                if (snareMode)
                {
                    const double w1 = act[1], w3 = act[3], w4 = act[4], ws = std::max (1e-3, w1 + w3 + w4);
                    atk = (s.atkDb[1] * w1 + s.atkDb[3] * w3 + s.atkDb[4] * w4) / ws;
                    sus = (s.susDb[1] * w1 + s.susDb[3] * w3 + s.susDb[4] * w4) / ws;
                }
                else { const int d = s.mode == modeKick ? 0 : s.mode == modeHats ? 2 : 5; atk = s.atkDb[d]; sus = s.susDb[d]; }
                const double g = gSm[0].run (s.tailDb * su + atk * a + sus * su) + lvl;
                const double top = gSm[2].run (crisp * a);
                maxTop = std::max (maxTop, top);
                const double G = dbToGain (g), Gt = dbToGain (top) - 1;
                // FAT on the drum's low end: split at ~2.5 x BODY Hz (the dry goes through the same split, so MIX never combs)
                double flo[2] = { 0, 0 }, fhi[2] = { 0, 0 };
                for (int c = 0; c < nc; ++c) ch[c].fx.split (x[c], flo[c], fhi[c]);
                for (int c = 0; c < nc; ++c) dryA[c] = flo[c] + fhi[c];
                maxGain = std::max (maxGain, fat[0].process (flo, nc, std::min (1.0, punch / 12.0 * gp)));
                for (int c = 0; c < nc; ++c)
                {
                    auto& C = ch[c];
                    const double xs = flo[c] + fhi[c];
                    const double hp = C.click2.process (C.click1.process (dryA[c]));
                    double e = std::tanh (hp * 5.0) * 0.2;
                    e = C.exHp2.process (e);
                    core[c] = (xs + hp * Gt) * G + e * exAmt * (0.3 + 0.7 * a) * 2.0;
                }
            }

            // KIT MAP parts: each one only while its drum is hitting
            for (int l = 0; l < 6; ++l)
            {
                if (actHold[l] > 0) --actHold[l]; else actT[l] *= actRel[l];      // hold through the body of the hit, then let go
                act[l] = actT[l] > act[l] ? actAtt * act[l] + (1 - actAtt) * actT[l] : std::max (actT[l], act[l] * actFall);   // never a jump
            }
            double lis[2] = { 0, 0 };
            for (int p = 0; p < s.numParts; ++p)
            {
                const auto& P = s.parts[p];
                if (p == s.listen)
                {
                    const double g = dbToGain (P.db * act[std::clamp (P.drum, 0, 5)]);
                    for (int c = 0; c < nc; ++c) { const double b = ch[c].partBp[p].process (core[c]); lis[c] = b * g; core[c] += (g - 1.0) * b; }
                    continue;
                }
                if (std::abs (P.db) < 0.01) continue;
                const double g = dbToGain (P.db * act[std::clamp (P.drum, 0, 5)]) - 1.0;
                for (int c = 0; c < nc; ++c) core[c] += g * ch[c].partBp[p].process (core[c]);
            }

            // glue (stereo linked)
            if (s.glue > 0.001)
            {
                const double lvl = gainToDb (nc > 1 ? std::max (std::abs (core[0]), std::abs (core[1])) : std::abs (core[0]));
                const double over = lvl - gThr;
                double gr = 0;
                if (over > gKnee / 2) gr = over * (1 - 1 / gRatio);
                else if (over > -gKnee / 2) gr = (1 - 1 / gRatio) * (over + gKnee / 2) * (over + gKnee / 2) / (2 * gKnee);
                glueEnv = gr > glueEnv ? gAtt * glueEnv + (1 - gAtt) * gr : gRel * glueEnv + (1 - gRel) * gr;
                const double g = dbToGain (-glueEnv + glueEnv * 0.5 * s.glue);
                ggSum += glueEnv;
                for (int c = 0; c < nc; ++c) core[c] *= g;
            }
            else glueEnv = 0;

            // darkness
            for (int c = 0; c < nc; ++c) core[c] = ch[c].darkHi.process (ch[c].darkLo.process (core[c]));

            // AIR: the two bands are always filtered (no click when it's turned up), added only when AIR is up
            {
                double h[2] {}, md[2] {}, ph = 0, pm = 0;
                for (int c = 0; c < nc; ++c)
                {
                    h[c] = 2.2 * ch[c].airHi.process (core[c]); md[c] = 0.5 * ch[c].airMid.process (core[c]);
                    ph = std::max (ph, h[c] * h[c]); pm = std::max (pm, md[c] * md[c]);
                }
                airEnvH += (1.0 - (ph > airEnvH ? airAtt : airRel)) * (ph - airEnvH);
                airEnvM += (1.0 - (pm > airEnvM ? airAtt : airRel)) * (pm - airEnvM);
                if (s.air > 0.0005)
                {
                    const double gH = s.air * dbToGain (airGainDb (airEnvH, 10.0, -30.0, 0.5));
                    const double gM = s.air * dbToGain (airGainDb (airEnvM, 6.0, -34.0, 0.7));
                    for (int c = 0; c < nc; ++c) core[c] += h[c] * gH + md[c] * gM;
                }
            }

            // BOOM: a tuned resonator fed by the low end (BUS: the kick's band), mono, under everything
            if (s.boom > 0.001)
            {
                const double in = bus ? 0.5 * (ch[0].boomLp.process (core[0]) + ch[nc - 1].boomLp.process (core[nc - 1])) : ch[0].boomLp.process (mono);
                const double r = boomRes.process (in) * s.boom * boomGain;      // a narrow band-pass rings quietly: its gain follows its Q
                const double y = std::tanh (r * 0.8) / 0.8;
                for (int c = 0; c < nc; ++c) core[c] += y;
            }
            for (int c = 0; c < 2; ++c)
            {
                bCore[c][i] = core[std::min (c, nc - 1)]; bDry[c][i] = dryA[std::min (c, nc - 1)];
                bLis[c][i] = lis[std::min (c, nc - 1)]; bIn[c][i] = x[std::min (c, nc - 1)];
            }
            bHit[i] = hit;
        }

        // ---- pass B: the parallel comp + dirt
        if (parOn)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) { bA[c][i] = bCore[c][i]; bB[c][i] = bCore[c][i]; }
            if (s.order == orderCompDirt) { compressBlock (bA, m, s, nc, acc); copyBlock (bA, bB, m); dirtBlock (bB, m, s, nc); }
            else if (s.order == orderDirtComp) { dirtBlock (bB, m, s, nc); copyBlock (bB, bA, m); compressBlock (bA, m, s, nc, acc); }
            else { compressBlock (bA, m, s, nc, acc); dirtBlock (bB, m, s, nc); }
            // the comp path has not been through the oversampler: delay it to line up with the dirt
            if (s.order != orderDirtComp)
                for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) bA[c][i] = dly[6 + c].process (bA[c][i]);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < m; ++i)
                    bPar[c][i] = ch[std::min (c, nc - 1)].retLp.process (ch[std::min (c, nc - 1)].retHp.process (cBlend * bA[c][i] + dBlend * bB[c][i]));
        }
        else
        {
            compEnv *= std::pow (0.999, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) { bPar[c][i] = 0; dly[6 + c].process (0); }
        }

        // ---- pass C: line up, level match, mix, out
        const double outG = dbToGain (s.outDb);
        const double lmA = std::exp (-1.0 / (1.5 * fs));
        const double ceiling = 0.98855;                                    // -0.1 dBFS
        for (int i = 0; i < m; ++i)
        {
            double wet[2], dryA[2], lis[2];
            for (int c = 0; c < 2; ++c)
            {
                wet[c] = dly[c].process (bCore[c][i]) + bPar[c][i];
                dryA[c] = dly[2 + c].process (bDry[c][i]);
                lis[c] = dly[4 + c].process (bLis[c][i]);
            }
            const double* x = nullptr; (void) x;
            colIn = std::max (colIn, (float) std::max (std::abs (bIn[0][i]), std::abs (bIn[1][i])));
            colOut = std::max (colOut, (float) std::max (std::abs (wet[0]), std::abs (wet[nc - 1])));
            int hit = bHit[i];
            if (tagHit) { hit = tagHit; tagHit = 0; }
            if (hit)
            {
                auto pri = [] (int h) { static const int p[] = { 9, 0, 1, 2, 0, 1, 1 }; return p[std::clamp (h, 0, 6)]; };
                if (! colHit || pri (hit) < pri (colHit)) colHit = hit;      // kick, then the snare family, then hats
            }
            if (++colCount >= colLen) pushColumn();
            {
                double pi = 0, pw = 0;
                for (int c = 0; c < nc; ++c) { pi += dryA[c] * dryA[c]; pw += wet[c] * wet[c]; }
                lmIn = lmA * lmIn + (1 - lmA) * pi; lmOut = lmA * lmOut + (1 - lmA) * pw;
                const double target = s.levelMatch ? std::clamp (std::sqrt (lmIn / std::max (lmOut, 1e-12)), 0.25, 4.0) : 1.0;
                lmGain = 0.9995 * lmGain + 0.0005 * target;
            }
            for (int c = 0; c < nc; ++c)
            {
                const double w = wet[c] * lmGain;
                double y;
                if (s.listen >= 0) y = std::clamp (lis[c] * 1.4, -1.0, 1.0);
                else if (s.delta) y = (w - dryA[c]) * s.mix * outG;
                else
                {
                    const double v = (dryA[c] * (1 - s.mix) + w * s.mix) * outG;
                    y = clip (v, s.clip, ceiling);
                    const double av = std::abs (v), ay = std::abs (y);
                    if (av > ay + 1e-6 && ay > 1e-9) { const float cdb = (float) gainToDb (av / ay); colClip = std::max (colClip, cdb); blockClip = std::max (blockClip, cdb); }
                }
                io[c][i0 + i] = (float) y;
                outPk[c] = std::max (outPk[c], (float) std::abs (y));
            }
            if (nc == 1) outPk[1] = outPk[0];
            {
                const double a = std::abs (dryA[0]), b = std::abs (io[0][i0 + i]);
                crestIn = std::max (crestIn, a); crestOut = std::max (crestOut, b);
                crestInRms += a * a; crestOutRms += b * b;
                if (++crestN >= (int) fs)
                {
                    const double ci = gainToDb (crestIn) - 0.5 * gainToDb (crestInRms / crestN), co = gainToDb (crestOut) - 0.5 * gainToDb (crestOutRms / crestN);
                    if (crestInRms / crestN > 1e-8) readout.crestDb.store ((float) (co - ci));
                    crestIn = crestOut = 0; crestInRms = crestOutRms = 0; crestN = 0;
                }
            }
        }
    }

    static void copyBlock (double (&from)[2][kChunk], double (&to)[2][kChunk], int m) { for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) to[c][i] = from[c][i]; }

    void compressBlock (double (&v)[2][kChunk], int m, const Settings& s, int nc, Acc& acc)
    {
        const double cAtt = std::exp (-1.0 / (std::max (0.05, s.cAttackMs) * 1e-3 * fs)), cRel = std::exp (-1.0 / (std::max (5.0, s.cReleaseMs) * 1e-3 * fs));
        const double cMakeup = -s.cThresh * (1 - 1 / s.cRatio) * 0.5;
        for (int i = 0; i < m; ++i)
        {
            const double lvl = gainToDb (nc > 1 ? std::max (std::abs (v[0][i]), std::abs (v[1][i])) : std::abs (v[0][i]));
            const double over = lvl - s.cThresh, kn = 3.0;
            double gr = 0;
            if (over > kn / 2) gr = over * (1 - 1 / s.cRatio);
            else if (over > -kn / 2) gr = (1 - 1 / s.cRatio) * (over + kn / 2) * (over + kn / 2) / (2 * kn);
            compEnv = gr > compEnv ? cAtt * compEnv + (1 - cAtt) * gr : cRel * compEnv + (1 - cRel) * gr;
            const double g = dbToGain (cMakeup - compEnv);
            v[0][i] *= g; v[1][i] *= g;
            acc.grSum += compEnv;
        }
    }

    // DIRT at the base rate, or oversampled 2x / 4x (linear-phase FIR; the latency is reported and matched)
    void dirtBlock (double (&v)[2][kChunk], int m, const Settings& s, int nc)
    {
        const int k = curOs == 0 ? 1 : curOs == 1 ? 2 : 4;
        const double rate = fs * k;
        const double drive = dbToGain (s.driveDb);
        const double dgA = std::exp (-1.0 / (0.4 * rate));
        const int crushHold = k * (1 + (int) std::lround (std::clamp (s.driveDb / 36.0, 0.0, 1.0) * 11));
        const double crushSteps = std::pow (2.0, 15.0 - 12.0 * std::clamp (s.driveDb / 36.0, 0.0, 1.0));
        auto shape = [&] (int c, double in)
        {
            auto& C = ch[c];
            double y;
            switch (s.dirt)
            {
                case dirtTape: { const double u = in * drive; y = std::tanh (u * 0.8) / 0.8; y = C.tapeLp.process (y); break; }
                case dirtTube: { const double u = in * drive; y = std::tanh (u + 0.3) - std::tanh (0.3); y = C.dc.process (y); break; }
                case dirtFuzz: { const double u = in * drive * 3.0; y = (u >= 0 ? 1 : -1) * (1 - std::exp (-std::abs (u))); break; }
                default:
                {
                    if (--C.holdN <= 0) { C.holdN = crushHold; C.held = std::round (std::clamp (in * std::sqrt (drive), -1.0, 1.0) * crushSteps) / crushSteps; }
                    y = C.held; break;
                }
            }
            return C.toneHi.process (C.toneLo.process (y));
        };
        auto gainStep = [&] (double pIn, double pOut)
        {
            dirtIn = dgA * dirtIn + (1 - dgA) * pIn;
            dirtOut = dgA * dirtOut + (1 - dgA) * pOut;
            dirtGain = std::clamp (std::sqrt (dirtIn / std::max (dirtOut, 1e-12)), 0.06, 8.0);
        };
        if (k == 1)
        {
            for (int i = 0; i < m; ++i)
            {
                double pIn = 0, pOut = 0, y[2];
                for (int c = 0; c < nc; ++c) { y[c] = shape (c, v[c][i]); pIn += v[c][i] * v[c][i]; pOut += y[c] * y[c]; }
                gainStep (pIn, pOut);
                for (int c = 0; c < 2; ++c) v[c][i] = y[std::min (c, nc - 1)] * dirtGain;
            }
            return;
        }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) osBuf[c][i] = (float) v[c][i];
        float* chans[2] = { osBuf[0], osBuf[1] };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) m);
        auto up = os[curOs - 1]->processSamplesUp (block);
        const int um = (int) up.getNumSamples();
        float* u0 = up.getChannelPointer (0); float* u1 = up.getChannelPointer (1);
        for (int i = 0; i < um; ++i)
        {
            double in[2] = { u0[i], u1[i] }, y[2];
            double pIn = 0, pOut = 0;
            for (int c = 0; c < nc; ++c) { y[c] = shape (c, in[c]); pIn += in[c] * in[c]; pOut += y[c] * y[c]; }
            gainStep (pIn, pOut);
            u0[i] = (float) (y[0] * dirtGain); u1[i] = (float) (y[nc - 1] * dirtGain);
        }
        os[curOs - 1]->processSamplesDown (block);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < m; ++i) v[c][i] = osBuf[c][i];
    }

    // a plain integer delay, to line everything up with the oversampled dirt
    struct Delay
    {
        std::array<double, 512> buf {}; int w = 0, d = 0;
        void setDelay (int n) { d = std::clamp (n, 0, 511); }
        void reset() { buf.fill (0); w = 0; }
        inline double process (double x) { if (d == 0) return x; buf[(size_t) w] = x; const int r = (w - d + 512) & 511; w = (w + 1) & 511; return buf[(size_t) r]; }
    };
    std::array<Delay, 8> dly;                     // core L/R, dry L/R, listen L/R, comp path L/R
    std::unique_ptr<juce::dsp::Oversampling<float>> os[2];
    int osLatency[2] {}, curOs = 0, lastOs = -1;
    Biquad boomRes; double boomState = 0, boomGain = 4;

public:
    static inline double clip (double x, int mode, double c)
    {
        const double a = std::abs (x), sg = x < 0 ? -1.0 : 1.0;
        if (mode == clipHard) return std::clamp (x, -c, c);
        const double t = mode == clipSoft ? 0.5 * c : 0.85 * c;               // knee start: SOFT from -6 dB, PUNCH from -1.4 dB
        if (a <= t) return x;
        const double r = c - t;
        return sg * (t + r * std::tanh ((a - t) / r));
    }

private:
    struct Chan
    {
        LR4 x1, x2, ap;
        LR4 fx;                                   // drum modes: FAT's split
        Biquad partBp[12];
        Biquad exHp1, exHp2, detF, body, click1, click2, darkLo, darkHi, tapeLp, dc, toneLo, toneHi, retHp, retLp;
        int holdN = 0; double held = 0;
        Biquad boomLp;
        Biquad airHi, airMid;
    };
    double airEnvH = 0, airEnvM = 0, airAtt = 0.98, airRel = 0.9995;
    // the added air's gain (dB) from its band's level: more when quiet, held back above THRESH
    static inline double airGainDb (double env, double maxDb, double threshDb, double slope)
    {
        const double db = 10.0 * std::log10 (env + 1e-20);
        double g = maxDb - 0.15 * (std::max (db, -90.0) + 60.0);
        if (db > threshDb) g -= slope * (db - threshDb);
        return std::min (g, maxDb + 12.0);
    }
    std::array<Chan, 2> ch;
    std::array<Detector, 3> det;
    std::array<Fatten, 2> fat;
    std::array<Smooth, 3> gSm;
    double fs = 48000;
    int lastMode = -1;
    int colLen = 720, colCount = 0, colHit = 0; float colIn = 0, colOut = 0;
    double glueEnv = 0, compEnv = 0, lmIn = 1e-6, lmOut = 1e-6, lmGain = 1, dirtIn = 1e-6, dirtOut = 1e-6, dirtGain = 1;
    double peakHold = 0, topHold = 0, crestIn = 0, crestOut = 0, crestInRms = 1e-9, crestOutRms = 1e-9; int crestN = 0;
    int holdSample[2] {};
    Settings last; bool haveLast = false;
    int actHold[6] {}, actHoldN[6] {};
    double act[6] {}, actT[6] {}, actRel[6] { 0.9999, 0.9999, 0.9999, 0.9999, 0.9999, 0.9999 }, actAtt = 0.98, actFall = 0.99;

    double bandMax[6] {}, bandMaxRel = 0.99999;
    // kick / hats / toms: the hit's strength is judged on its peak over the next 6 ms, then it goes to the scan
    int deferN[6] {}; double deferPeak[6] {}; long long deferPos[6] {};
    int kickAgo = 1 << 30, tagHit = 0;
    void startHit (int lane, double level)
    {
        actT[lane] = 1.0; actHold[lane] = actHoldN[lane];
        if (lane == 0) kickAgo = 0;
        deferN[lane] = std::max (8, (int) std::lround (0.006 * fs)); deferPeak[lane] = level; deferPos[lane] = ringWrite.load (std::memory_order_relaxed);
    }
    void trackHit (int lane, double level)
    {
        if (deferN[lane] <= 0) return;
        deferPeak[lane] = std::max (deferPeak[lane], level);
        if (--deferN[lane] == 0) onHit (lane, deferPeak[lane], false, deferPos[lane]);
    }
    void onHit (int lane, double level, bool forceStrong = false, long long atPos = -1)
    {
        actT[lane] = 1.0; actHold[lane] = actHoldN[lane];
        // for the scan: a hit only counts when it is a real one for this drum, not a quiet echo of another drum in its band
        const bool strong = forceStrong || level >= (lane == 0 ? 0.45 : 0.3) * bandMax[lane];
        if (strong) { static const int code[] = { 1, 2, 3, 5, 6, 4 }; tagHit = code[std::clamp (lane, 0, 5)]; }
        bandMax[lane] = std::max (bandMax[lane], level);
        const int w = hitWrite.load (std::memory_order_relaxed);
        hitQ[(size_t) (w % kHitQ)] = { atPos >= 0 ? atPos : ringWrite.load (std::memory_order_relaxed), lane, strong };
        hitWrite.store (w + 1, std::memory_order_release);
    }

    // ---- snare hits: SNARE (accent), RIM, GHOST. Decided ~4 ms into the hit (zero latency: the start of
    //      a hit is treated as an accent; what follows the decision follows its own settings).
    struct SnareFeat { Biquad body, knock, ring, wires; };
    SnareFeat sf;
    int snPending = 0, snKind = 1, snWin = 192, snEarly = 72;
    long long snPos = 0;
    double snPeak = 0, snRef = 0, snRefRel = 0.9999, eBody = 0, eKnock = 0, eRing = 0, eWires = 0;
    Smooth gpSm;
    double sn = 0;      // the mono input, for the features

    void snareOnset (double level)
    {
        snPending = snWin; snPos = ringWrite.load (std::memory_order_relaxed);
        snPeak = level; snLowPeak = 0; eBody = eKnock = eRing = eWires = 0;
        snKind = 1;
        actT[1] = 1.0; actHold[1] = actHoldN[1];   // until we know: an accent
        actT[3] = actT[4] = 0; actHold[3] = actHold[4] = 0;   // a new snare hit ends the last rim / ghost
    }
    double snLowPeak = 0;
    void snareTrack (double mono, double level, double low, const Settings& s, int& hit)
    {
        (void) hit;
        const double b = sf.body.process (mono), k = sf.knock.process (mono), r = sf.ring.process (mono), w = sf.wires.process (mono);
        snRef *= snRefRel;
        if (kickAgo < (1 << 30)) ++kickAgo;
        if (snPending <= 0) return;
        eBody += b * b; eKnock += k * k; eRing += r * r; eWires += w * w;
        snPeak = std::max (snPeak, level);
        snLowPeak = std::max (snLowPeak, low);
        --snPending;
        if (snPending == snWin - snEarly && snRef > 0 && snPeak < snRef * dbToGain (-s.ghostThrDb))
        {
            // quiet already after 1.5 ms: a ghost (until the rim test says otherwise)
            snKind = 4; actT[1] = 0; actHold[1] = 0; actT[4] = 1; actHold[4] = actHoldN[4];
        }
        if (snPending > 0) return;
        // decide
        auto db = [] (double e) { return 10.0 * std::log10 (e + 1e-14); };
        const double B = db (eBody), K = db (eKnock), R = db (eRing), W = db (eWires);
        const double sense = std::clamp (s.rimSense, 0.0, 1.0);
        const bool crossStick = K - std::max (B, W) > 9.0 - 10.0 * sense && W - K < -4.0;
        const bool rimShot = R - B > 7.0 - 10.0 * sense && R - K > 2.0 && W > B - 18.0;
        const bool ghost = snRef > 0 && snPeak < snRef * dbToGain (-s.ghostThrDb);
        // hats leak into the snare's band too: all top, no body. Not a snare hit either.
        if (W - B > 12.0 && W - K > 8.0 && snPeak < snRef * 0.5) { actT[1] = 0; actT[4] = 0; actHold[1] = actHold[4] = 0; snKind = 1; return; }
        // in BUS, a kick also shows up a little in the snare's band: that is not a snare hit
        if (s.mode == modeBus && snLowPeak >= 0.3 * bandMax[0] && bandMax[0] > 0 && snPeak < snRef * 0.5) { actT[1] = 0; actT[4] = 0; actHold[1] = actHold[4] = 0; snKind = 1; return; }
        int kind = 1;
        if (crossStick || rimShot) kind = 3;
        else if (ghost) kind = 4;
        if (kind == 1) snRef = std::max (snRef, snPeak);
        snKind = kind;
        if (kind != 1) { actT[1] = 0; actHold[1] = 0; } else actT[1] = 1;
        if (kind != 4) { actT[4] = 0; actHold[4] = 0; }
        onHit (kind == 1 ? 1 : kind, snPeak, kind != 1, snPos);
    }

    void pushColumn()
    {
        const int w = colWrite.load (std::memory_order_relaxed);
        cols[(size_t) (w % kCols)] = { colIn, colOut, colClip, colHit };
        colWrite.store (w + 1, std::memory_order_release);
        colIn = colOut = 0; colClip = 0; colHit = 0; colCount = 0;
    }

    void tuneDetectors (int mode)
    {
        switch (mode)
        {
            case modeBus:
                det[0].tune (fs, 0.6, 10, 40, 250);   // kick band
                det[1].tune (fs, 0.3, 7, 25, 200);   // snare band
                det[2].tune (fs, 0.1, 3, 15, 90);     // hats band
                break;
            case modeKick:  det[0].tune (fs, 0.5, 10, 40, 300); break;
            case modeSnare: det[0].tune (fs, 0.3, 7, 25, 220); break;
            case modeHats:  det[0].tune (fs, 0.1, 3, 15, 100); break;
            default:        det[0].tune (fs, 0.5, 9, 45, 350); break;
        }
        for (auto& d : det) d.reset();
        auto rel = [this] (double sec) { return std::exp (-1.0 / (sec * fs)); };
        actRel[0] = rel (0.3); actRel[1] = rel (0.25); actRel[2] = rel (0.09); actRel[3] = rel (0.2); actRel[4] = rel (0.3); actRel[5] = rel (0.4);
        const double hold[6] = { 0.12, 0.1, 0.03, 0.08, 0.1, 0.15 };
        for (int l = 0; l < 6; ++l) actHoldN[l] = (int) std::lround (hold[l] * fs);
    }

    void setFilters (const Settings& s, bool force)
    {
        const bool first = force || ! haveLast;
        for (auto& c : ch)
        {
            if (first)
            {
                c.exHp1.highpass (fs, 2500); c.exHp2.highpass (fs, 5000, 0.6);
            }
            if (first || s.mode != last.mode || s.bodyHz != last.bodyHz || s.clickHz != last.clickHz)
            {
                const double body = std::clamp (s.bodyHz, 20.0, 2000.0), click = std::clamp (s.clickHz, 500.0, 16000.0);
                c.body.bandpass (fs, body, 1.4);
                { const double fc = std::clamp (body * 2.5, 120.0, 500.0); if (first) c.fx.set (fs, fc); else c.fx.setKeep (fs, fc); }
                c.click1.highpass (fs, click); c.click2.highpass (fs, click);
                // the detector listens around the drum: kick/toms below the click, hats from the click up
                if (s.mode == modeHats) c.detF.highpass (fs, std::max (2000.0, click * 0.6));
                else if (s.mode == modeSnare) c.detF.bandpass (fs, std::max (150.0, body * 1.2), 0.5);
                else c.detF.lowpass (fs, std::max (90.0, body * 2.5));
            }
            if (first || s.xoLow != last.xoLow || s.xoHigh != last.xoHigh)
            {
                const double lo = std::clamp (s.xoLow, 60.0, 400.0), hi = std::clamp (s.xoHigh, 1500.0, 12000.0);
                if (first) { c.x1.set (fs, lo); c.x2.set (fs, hi); c.ap.set (fs, hi); }
                else { c.x1.setKeep (fs, lo); c.x2.setKeep (fs, hi); c.ap.setKeep (fs, hi); }
            }
            for (int p = 0; p < s.numParts; ++p)
                if (first || p >= last.numParts || s.parts[p].hz != last.parts[p].hz || s.parts[p].q != last.parts[p].q)
                    c.partBp[p].bandpass (fs, std::clamp (s.parts[p].hz, 20.0, 20000.0), std::max (0.3, s.parts[p].q));
            if (first || s.dark != last.dark)
            {
                const double d = s.dark;
                c.darkHi.shelf (true, fs, 2500, d > 0 ? -10 * d : -6 * d);
                c.darkLo.shelf (false, fs, 220, d > 0 ? 3 * d : 2 * d);
            }
            if (first || s.tone != last.tone)
            {
                const double r = fs * (curOs == 0 ? 1 : curOs == 1 ? 2 : 4);
                c.toneHi.shelf (true, r, 1500, 7 * s.tone);
                c.toneLo.shelf (false, r, 500, -4 * s.tone);
                c.dc.highpass (r, 12); c.tapeLp.lowpass (r, 14000);
            }
            if (first) { c.airHi.highpass (fs, 9000); c.airMid.highpass (fs, 3500); }
            if (first || s.boomHz != last.boomHz) c.boomLp.lowpass (fs, std::clamp (s.boomHz * 2.5, 60.0, 400.0));
            if (first || s.hpHz != last.hpHz || s.lpHz != last.lpHz)
            {
                c.retHp.highpass (fs, std::clamp (s.hpHz, 20.0, 2000.0));
                c.retLp.lowpass (fs, std::clamp (s.lpHz, 1000.0, 22000.0));
            }
        }
        if (first || s.boomHz != last.boomHz || s.boomDecayMs != last.boomDecayMs)
        {
            // a band-pass with 0 dB at its peak; its bandwidth sets how long it rings: Q = pi * f * T
            const double f = std::clamp (s.boomHz, 25.0, 150.0), T = std::clamp (s.boomDecayMs, 30.0, 2000.0) * 1e-3;
            const double q = std::clamp (kPi * f * T, 0.7, 200.0);
            boomRes.bandpass (fs, f, q);
            boomGain = 2.0 * std::sqrt (q);
        }
        last = s; haveLast = true;
    }
};
} // namespace imp
