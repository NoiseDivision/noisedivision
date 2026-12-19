#pragma once
// SOLID: a bus compressor. The core is fitted to measurements of the classic console bus compressor
// (renders through a software model of it): a log-domain level detector (the louder channel, or mid and side),
// a soft-knee gain computer whose knee and real ratio depend on the RATIO switch, and an AUTO release made of a
// fast and a slow detector. Around it: sidechain HPF, RANGE, MIX, PEAK CLIP, lookahead, ANALOG colour, and the
// helpers: LUFS MATCH, TONE LOCK, PUNCH, ANTI-PUMP, the song map and LEARN.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace sd
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToGain (float d) { return std::pow (10.0f, d * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1e-9f)); }

// ---- the fitted model (see tests/fit): per ratio, the threshold at THRESHOLD = -10, the real ratio, the knee
struct RatioModel { float T, ratio, knee; };
inline RatioModel ratioModel (int r)        // r: 0 = 1.5, 1 = 2, 2 = 4, 3 = 10
{
    static const RatioModel m[4] = { { -45.5f, 1.75f, 28.0f },        // 1.5: extrapolated (not measured)
                                     { -43.962f, 2.502f, 25.715f },
                                     { -41.581f, 3.674f, 22.611f },
                                     { -36.863f, 10.748f, 14.205f } };
    return m[std::clamp (r, 0, 3)];
}
struct TimeModel
{
    float attackScale = 1.3245f, releaseScale = 0.2769f, floorDb = -45.70f;
    // AUTO: a fast path (the detector with a short release) and a slow path that smooths the gain reduction itself:
    // GR = w * fast + (1 - w) * slow (never less than the fast path). Fitted to 14 renders of the reference.
    float autoFast = 0.0761f, autoCharge = 0.8818f, autoSlow = 3.8621f, autoWeight = 0.1325f;
    float knobA = 1.6786f, knobB = -0.0157f;                       // the THRESHOLD knob's taper: T += a*(k+10) + b*(k+10)^2
};
inline TimeModel& timeModel() { static TimeModel t; return t; }

inline const float kRatios[4] = { 1.5f, 2.0f, 4.0f, 10.0f };
inline const float kAttacks[6] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };   // ms
inline const float kReleases[4] = { 0.1f, 0.3f, 0.6f, 1.2f };                // s; index 4 = AUTO

struct Settings
{
    float threshold = 0;        // -15 .. +15 (the knob, as on the console)
    int ratio = 1, attack = 5, release = 4;    // release 4 = AUTO
    float makeup = 0, range = 20, scHpf = 0, mix = 1;   // scHpf 0 = off
    bool link = true, ms = false, extSc = false, peakClip = false, lookahead = false, delta = false, power = true;
    int analog = 0;             // 0 off, 1 on, 2 on + noise
    int flavour = 0;            // AUTO: 0 classic, 1 smooth, 2 punch
    bool tempo = false;
    bool lufs = false, toneLock = false;
    int antiPump = 1;           // 0 off, 1 warn, 2 fix
    int oversampling = 1;       // 0 off, 1 2x, 2 4x (the ANALOG stage and PEAK CLIP)
};

// the knee curve: gain reduction (dB, <= 0) for a level o dB over the threshold
inline float gainCurve (float o, float ratio, float knee)
{
    const float slope = 1.0f / ratio - 1.0f;
    if (2 * o < -knee) return 0.0f;
    if (2 * o > knee) return slope * o;
    const float k = o + knee * 0.5f;
    return slope * k * k / (2 * knee);
}
inline float thresholdFor (const Settings& s)
{
    const float k = s.threshold + 10.0f;
    return ratioModel (s.ratio).T + timeModel().knobA * k + timeModel().knobB * k * k;
}

// a biquad (transposed direct form II)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    { b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0); a1 = (float) (na1 / na0); a2 = (float) (na2 / na0); }
    void highpass (double fs, double f, double q = 0.7071)
    {
        const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowpass (double fs, double f, double q = 0.7071)
    {
        const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void shelf (double fs, double f, double gainDb, bool high, double sl = 0.7)
    {
        const double A = std::pow (10.0, gainDb / 40), w = 2 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt ((A + 1 / A) * (1 / sl - 1) + 2), sa = 2 * std::sqrt (A) * al;
        if (high) set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                       (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        else set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                  (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
};

// K-weighting (BS.1770): a high shelf and a high-pass, for loudness
struct KWeight
{
    Biquad a, b;
    void prepare (double fs) { a.shelf (fs, 1681.97, 4.0, true, 1.0); b.highpass (fs, 38.13, 0.5); }
    float process (float x) { return b.process (a.process (x)); }
};

// the detector: the level in dB, smoothed in the log domain (attack / release); AUTO adds a slow branch
struct Detector
{
    float y = -120, gs = 0;
    float process (float levelDb, float aA, float aR)
    {
        y = levelDb > y ? aA * y + (1 - aA) * levelDb : aR * y + (1 - aR) * levelDb;
        return y;
    }
    // AUTO's slow path: the gain reduction itself, smoothed (charges in about a second, lets go over several)
    float autoGain (float gc, float aC, float aS, float w)
    {
        gs = gc < gs ? aC * gs + (1 - aC) * gc : aS * gs + (1 - aS) * gc;
        const float g = w * gc + (1 - w) * gs;
        return std::min (g, gc);
    }
    void reset (float f) { y = f; gs = 0; }
};

// the ANALOG stage: a little VCA-style 2nd and 3rd harmonic, more with more gain reduction
inline float analogShape (float x, float grDb, float& dcState)
{
    const float amt = 0.010f + 0.004f * std::min (-grDb, 12.0f);
    float y = x + amt * 0.35f * x * x - amt * 0.33f * x * x * x;
    dcState += 0.0005f * (y - x - dcState);           // keep the even harmonic's DC out
    return y - dcState;
}
// PEAK CLIP, like a fast limiter with a medium knee: linear to -2 dB, smoothly to a ceiling of -0.3 dB
inline float peakClip (float x)
{
    const float a = std::abs (x), lin = 0.7943f, ceil_ = 0.9661f;
    if (a <= lin) return x;
    const float t = (a - lin) / (ceil_ - lin);
    const float y = lin + (ceil_ - lin) * std::tanh (t);
    return x < 0 ? -y : y;
}

// a simple 2x / 4x oversampler (half-band IIR polyphase would be cheaper; this is a windowed-sinc FIR pair)
struct Oversampler
{
    int factor = 1, taps = 0; std::vector<float> h; std::vector<float> upHist, dnHist; int upPos = 0, dnPos = 0;
    Oversampler() { h.reserve (24 * 4 + 1); upHist.reserve (24 * 4 + 1); dnHist.reserve (24 * 4 + 1); }   // room for 4x, so a change of oversampling takes no memory on the audio thread
    void prepare (int f)
    {
        factor = f; if (f == 1) { taps = 0; return; }
        taps = 24 * f + 1; h.assign ((size_t) taps, 0);
        const double fc = 0.5 / f * 0.9; double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            const double n = i - (taps - 1) / 2.0, x = 2 * kPi * fc * n;
            const double sinc = n == 0 ? 2 * fc : std::sin (x) / (kPi * n);
            const double win = 0.42 - 0.5 * std::cos (2 * kPi * i / (taps - 1)) + 0.08 * std::cos (4 * kPi * i / (taps - 1));
            h[(size_t) i] = (float) (sinc * win); sum += h[(size_t) i];
        }
        for (auto& v : h) v = (float) (v / sum);
        upHist.assign ((size_t) taps, 0); dnHist.assign ((size_t) taps, 0); upPos = dnPos = 0;
    }
    int latency() const { return factor == 1 ? 0 : (taps - 1) / factor; }   // up and down: (taps-1)/2 each, at the high rate
    template <typename F> float process (float x, F&& fn)
    {
        if (factor == 1) return fn (x);
        float out = 0;
        for (int k = 0; k < factor; ++k)
        {
            upHist[(size_t) upPos] = k == 0 ? x * (float) factor : 0.0f;
            float u = 0; int p = upPos;
            for (int i = 0; i < taps; ++i) { u += h[(size_t) i] * upHist[(size_t) p]; if (--p < 0) p = taps - 1; }
            if (++upPos == taps) upPos = 0;
            const float v = fn (u);
            dnHist[(size_t) dnPos] = v;
            if (k == factor - 1)
            {
                int q = dnPos; float d = 0;
                for (int i = 0; i < taps; ++i) { d += h[(size_t) i] * dnHist[(size_t) q]; if (--q < 0) q = taps - 1; }
                out = d;
            }
            if (++dnPos == taps) dnPos = 0;
        }
        return out;
    }
};

// ---- the engine
class Engine
{
public:
    static constexpr int kMapPoints = 6000;          // the song map: 10 points a second, 10 minutes
    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate; block = maxBlock;
        for (auto* k : { &kIn[0], &kIn[1], &kOut[0], &kOut[1] }) k->prepare (fs);
        laLen = (int) std::round (0.002 * fs);
        const int dl = laLen + 512 + maxBlock + 8;
        for (auto& d : delay) d.assign ((size_t) dl, 0.0f);
        dpos = 0;
        for (auto& d : det) d.reset (-120);
        osFactorNow = -1;
        clearMap();
        reset();
    }
    void reset()
    {
        inPow = outPow = 1e-6; autoGainDb = 0; toneLowDb = toneHighDb = 0;
        for (auto& b : tonePow) b = 1e-6;
        for (auto& f : toneFilt) f.reset();
        for (auto& h : scHp) h.reset();
        lastHp = -1; pumpMetric = 0; releaseMul = 1; powerS = 1;
        pumpInit = 0; pumpPow = 0; susS = 0; lastMapIdx = -1;
        for (auto& d : dcA) d = 0;
        crestIn = crestOut = 0; punchDb = 0; winN = 0; winPkIn = winPkOut = 0; winSqIn = winSqOut = 0;
    }
    int latency() const { return (s.lookahead ? laLen : 0) + osLatency; }
    void setSettings (const Settings& n)
    {
        s = n;
        const int osf = s.oversampling == 2 ? 4 : (s.oversampling == 1 ? 2 : 1);   // ready before the latency is reported
        if (osf != osFactorNow) { for (auto& o : os) o.prepare (osf); osFactorNow = osf; osLatency = os[0].latency(); }
    }
    void setTempo (double bpm) { tempoBpm = bpm; }
    void setTransport (bool playing, double seconds) { isPlaying = playing; posSec = seconds; }

    // process a block; sc may be null (no external sidechain)
    void process (float* L, float* R, const float* scL, const float* scR, int n)
    {
        const bool stereo = R != nullptr;
        const auto& tm = timeModel();
        const auto rm = ratioModel (s.ratio);
        // the oversampler follows the setting
        const int osf = s.oversampling == 2 ? 4 : (s.oversampling == 1 ? 2 : 1);
        if (osf != osFactorNow) { for (auto& o : os) o.prepare (osf); osFactorNow = osf; osLatency = os[0].latency(); }
        if (s.scHpf != lastHp)
        {
            lastHp = s.scHpf;
            for (auto& h : scHp) if (s.scHpf > 1) h.highpass (fs, s.scHpf, 0.5);   // gentle: 2nd order, low Q
        }
        // time constants
        const float att = kAttacks[std::clamp (s.attack, 0, 5)] * 0.001f * tm.attackScale;
        const bool autoRel = s.release >= 4;
        float rel = autoRel ? tm.autoFast : kReleases[std::clamp (s.release, 0, 3)] * tm.releaseScale;
        float slow = tm.autoSlow, charge = tm.autoCharge, w = tm.autoWeight;
        if (autoRel)
        {
            if (s.flavour == 1) { rel *= 1.5f; slow *= 1.3f; w *= 0.5f; }                // SMOOTH: almost all slow path
            else if (s.flavour == 2) { slow *= 0.6f; charge *= 0.7f; w = 0.45f; }        // PUNCH: more fast path, quicker back
        }
        if (s.tempo && tempoBpm > 20)                    // the release, rounded to a note length
        {
            const double beat = 60.0 / tempoBpm;
            const double full = rel * 4.0;               // about where the gain is back
            double best = beat, bd = 1e9;
            for (double m : { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 })
            { const double d = std::abs (std::log (beat * m / full)); if (d < bd) { bd = d; best = beat * m; } }
            rel = (float) (best / 4.0);
        }
        rel *= releaseMul;                               // ANTI-PUMP FIX lengthens it, and leans on the slow branch
        if (autoRel && releaseMul > 1) w /= 1.0f + 0.6f * (releaseMul - 1.0f);
        const float aA = att > 0 ? std::exp (-1.0f / (att * (float) fs)) : 0.0f;
        const float aR = std::exp (-1.0f / (rel * (float) fs));
        const float aS = std::exp (-1.0f / (slow * releaseMul * (float) fs));
        const float aC = std::exp (-1.0f / (charge * (float) fs));
        const float T = thresholdFor (s), ratio = rm.ratio, knee = rm.knee, range = s.range;
        const float makeup = s.makeup, mix = s.mix;
        const int dl = (int) delay[0].size();
        const int la = s.lookahead ? laLen : 0;
        const float powerTarget = s.power ? 1.0f : 0.0f, powerStep = 1.0f / (0.03f * (float) fs);
        const float aLufs = std::exp (-1.0f / (1.5f * (float) fs)), aAuto = std::exp (-1.0f / (2.0f * (float) fs));
        const float aTone = std::exp (-1.0f / (5.0f * (float) fs));
        // tone lock's correction filters follow its (slow) analysis once a block
        if (s.toneLock)
        {
            toneFilt[0].shelf (fs, 150, toneLowDb, false); toneFilt[1].shelf (fs, 150, toneLowDb, false);
            toneFilt[2].shelf (fs, 5000, toneHighDb, true); toneFilt[3].shelf (fs, 5000, toneHighDb, true);
        }
        float grBlock = 0;
        for (int i = 0; i < n; ++i)
        {
            const float xl = L[i], xr = stereo ? R[i] : xl;
            // the sidechain: the external input, or the music; high-passed
            float sl = scL ? scL[i] : xl, sr = scR ? scR[i] : (scL ? scL[i] : xr);
            if (s.scHpf > 1) { sl = scHp[0].process (sl); sr = scHp[1].process (sr); }
            float g0, g1;                                       // gain reduction (dB) for the two lanes
            if (s.ms)
            {
                const float m = 0.5f * (sl + sr), sd_ = 0.5f * (sl - sr);
                g0 = lane (0, std::abs (m) * 1.41f, aA, aR, autoRel, aC, aS, w, T, ratio, knee, range, tm.floorDb);
                g1 = lane (1, std::abs (sd_) * 1.41f, aA, aR, autoRel, aC, aS, w, T, ratio, knee, range, tm.floorDb);
            }
            else if (s.link || ! stereo)
            {
                g0 = g1 = lane (0, std::max (std::abs (sl), std::abs (sr)), aA, aR, autoRel, aC, aS, w, T, ratio, knee, range, tm.floorDb);
            }
            else
            {
                g0 = lane (0, std::abs (sl), aA, aR, autoRel, aC, aS, w, T, ratio, knee, range, tm.floorDb);
                g1 = lane (1, std::abs (sr), aA, aR, autoRel, aC, aS, w, T, ratio, knee, range, tm.floorDb);
            }
            // the audio, delayed for lookahead
            delay[0][(size_t) dpos] = xl; delay[1][(size_t) dpos] = xr;
            const int rp = ((dpos - la) % dl + dl) % dl;
            const float dlx = delay[0][(size_t) rp], drx = delay[1][(size_t) rp];
            float yl, yr;
            const float G0 = dbToGain (g0), G1 = dbToGain (g1);
            if (s.ms)
            {
                const float m = 0.5f * (dlx + drx) * G0, sd_ = 0.5f * (dlx - drx) * G1;
                yl = m + sd_; yr = m - sd_;
            }
            else { yl = dlx * G0; yr = drx * G1; }
            const float grNow = std::min (g0, g1);
            grBlock = std::min (grBlock, grNow);
            // DELTA: what the compressor takes away
            if (s.delta) { yl = dlx - yl; yr = drx - yr; }
            // TONE LOCK (corrects the long-term tonal change), measured on the compressed sound against the input
            if (s.toneLock && ! s.delta)
            {
                yl = toneFilt[2].process (toneFilt[0].process (yl));
                yr = toneFilt[3].process (toneFilt[1].process (yr));
            }
            // LUFS MATCH: K-weighted power before and after; the difference becomes gain, slowly
            const float ki = 0.5f * (sq (kIn[0].process (dlx)) + sq (kIn[1].process (drx)));
            const float ko = 0.5f * (sq (kOut[0].process (yl)) + sq (kOut[1].process (yr)));
            if (ki > 1e-7f)                                     // gate: only while there is music
            {
                inPow = aLufs * inPow + (1 - aLufs) * ki;
                outPow = aLufs * outPow + (1 - aLufs) * ko;
                const float want = s.lufs && ! s.delta ? std::clamp (10.0f * std::log10 ((float) (inPow / std::max (outPow, 1e-12))), -6.0f, 24.0f) : 0.0f;
                autoGainDb = aAuto * autoGainDb + (1 - aAuto) * want;
                // tone lock's analysis: low (<150) and high (>5k) power, in and out
                if (s.toneLock) toneAnalyse (dlx + drx, yl + yr, aTone);
            }
            const float post = dbToGain (makeup + (s.lufs ? autoGainDb : 0.0f));
            if (! s.delta) { yl *= post; yr *= post; }
            // ANALOG and PEAK CLIP, oversampled
            if (s.analog > 0 || s.peakClip || osFactorNow > 1)    // always through the oversampler when it's on: the latency stays the same
            {
                yl = os[0].process (yl, [&] (float v) { if (s.analog > 0) v = analogShape (v, grNow, dcA[0]); return s.peakClip ? peakClip (v) : v; });
                yr = os[1].process (yr, [&] (float v) { if (s.analog > 0) v = analogShape (v, grNow, dcA[1]); return s.peakClip ? peakClip (v) : v; });
            }
            if (s.analog == 2) { yl += noise() * 2.5e-6f; yr += noise() * 2.5e-6f; }   // about -112 dBFS
            // MIX with the dry (aligned with the latency)
            const int dp = ((dpos - latency()) % dl + dl) % dl;
            const float dryL = delay[0][(size_t) dp], dryR = delay[1][(size_t) dp];
            if (! s.delta) { yl = dryL + (yl - dryL) * mix; yr = dryR + (yr - dryR) * mix; }
            // POWER: off passes the dry sound, at the same latency
            powerS += std::clamp (powerTarget - powerS, -powerStep, powerStep);
            if (powerS < 1) { yl = dryL + (yl - dryL) * powerS; yr = dryR + (yr - dryR) * powerS; }
            // the meters' helpers
            punchStep (std::max (std::abs (dlx), std::abs (drx)), std::max (std::abs (yl), std::abs (yr)), 0.5f * (dlx * dlx + drx * drx), 0.5f * (yl * yl + yr * yr));
            pumpStep (grNow, std::max (std::abs (dlx), std::abs (drx)));
            if (++dpos == dl) dpos = 0;
            L[i] = yl; if (stereo) R[i] = yr;
        }
        grDb.store (grBlock);
        // ANTI-PUMP FIX: lengthen the release while it pumps; relax back when it is clean
        if (s.antiPump == 2 && autoRel)
        {
            const float sec = (float) n / (float) fs;
            if (pumpMetric > 1.0f) releaseMul = std::min (8.0f, releaseMul * std::pow (2.2f, sec));
            else if (pumpMetric < 0.7f) releaseMul = std::max (1.0f, releaseMul * std::pow (0.85f, sec));
        }
        else releaseMul = 1;
        pumpOut.store (pumpMetric);
        punchOut.store (punchDb);
        autoGainOut.store (autoGainDb);
        // the song map: gain reduction and input level, at the transport's position
        if (isPlaying)
        {
            const int idx = (int) (posSec * 10.0);
            if (idx >= 0 && idx < kMapPoints)
            {
                const float old = map[(size_t) idx].load();       // a new pass over this point replaces it
                map[(size_t) idx].store (idx == lastMapIdx ? std::min (old, grBlock) : grBlock);
                lastMapIdx = idx; mapNow.store (idx);
                mapSet[(size_t) idx].store (true);
                mapMax.store (std::max (mapMax.load(), idx));
            }
            posSec += (double) n / fs;
        }
        // LEARN: the detector's level, while learning
        if (learning.load())
        {
            if (learnCount < (int) learnHist.size()) learnHist[(size_t) learnCount++] = det[0].y;
        }
    }

    // LEARN: start collecting; stop and compute the THRESHOLD that gives the target gain reduction on the loudest part
    void learnStart() { learnCount = 0; learnHist.assign (20000, -120.0f); learning.store (true); }
    float learnStop (float targetDb)                  // returns the THRESHOLD knob value (-15 .. 15), or NaN
    {
        learning.store (false);
        if (learnCount < 20) return std::nanf ("");
        std::vector<float> v (learnHist.begin(), learnHist.begin() + learnCount);
        std::sort (v.begin(), v.end());
        const float loud = v[(size_t) (0.95 * (v.size() - 1))];            // the loudest part's level
        const auto rm = ratioModel (s.ratio);
        float lo = -60, hi = 20;                                           // find T: gainCurve(loud - T) = -target
        for (int k = 0; k < 60; ++k)
        {
            const float mid = 0.5f * (lo + hi);
            if (-gainCurve (loud - mid, rm.ratio, rm.knee) > targetDb) lo = mid; else hi = mid;
        }
        const float T = 0.5f * (lo + hi);
        // invert the taper: b*k^2 + a*k - (T - rm.T) = 0
        const float a = timeModel().knobA, b = timeModel().knobB, c = -(T - rm.T);
        const float disc = std::max (0.0f, a * a - 4 * b * c);
        const float k = (-a + std::sqrt (disc)) / (2 * b);
        return std::clamp (k - 10.0f, -15.0f, 15.0f);
    }

    // read by the UI
    std::atomic<float> grDb { 0 }, pumpOut { 0 }, punchOut { 0 }, autoGainOut { 0 };
    std::array<std::atomic<float>, kMapPoints> map {};
    std::array<std::atomic<bool>, kMapPoints> mapSet {};
    std::atomic<int> mapMax { -1 }, mapNow { -1 };
    std::atomic<bool> learning { false };
    void clearMap() { for (auto& m : map) m.store (0.0f); for (auto& m : mapSet) m.store (false); mapMax.store (-1); mapNow.store (-1); }

private:
    static float sq (float v) { return v * v; }
    float lane (int k, float level, float aA, float aR, bool autoRel, float aC, float aS, float w, float T, float ratio, float knee, float range, float floorDb)
    {
        const float d = det[k].process (std::max (gainToDb (level), floorDb), aA, aR);
        float gc = gainCurve (d - T, ratio, knee);
        if (autoRel) gc = det[k].autoGain (gc, aC, aS, w);
        return std::max (gc, -range);
    }
    void toneAnalyse (float in, float out, float a)
    {
        const float il = toneSplit[0].process (in), ol = toneSplit[1].process (out);
        const float ih = toneSplit[2].process (in), oh = toneSplit[3].process (out);
        tonePow[0] = a * tonePow[0] + (1 - a) * il * il; tonePow[1] = a * tonePow[1] + (1 - a) * ol * ol;
        tonePow[2] = a * tonePow[2] + (1 - a) * ih * ih; tonePow[3] = a * tonePow[3] + (1 - a) * oh * oh;
        const float tot = (float) (inPow / std::max (outPow, 1e-12));          // remove the overall level change
        const float wl = std::clamp (10.0f * std::log10 (tonePow[0] / std::max (tonePow[1] * tot, 1e-12f)), -1.5f, 1.5f);
        const float wh = std::clamp (10.0f * std::log10 (tonePow[2] / std::max (tonePow[3] * tot, 1e-12f)), -1.5f, 1.5f);
        toneLowDb += 0.0002f * (wl - toneLowDb); toneHighDb += 0.0002f * (wh - toneHighDb);
    }
    void punchStep (float pkIn, float pkOut, float sqIn, float sqOut)
    {
        winPkIn = std::max (winPkIn, pkIn); winPkOut = std::max (winPkOut, pkOut); winSqIn += sqIn; winSqOut += sqOut;
        if (++winN < (int) (0.4 * fs)) return;
        const float rIn = std::sqrt (winSqIn / winN), rOut = std::sqrt (winSqOut / winN);
        if (rIn > 1e-4f && rOut > 1e-6f)
        {
            const float c = gainToDb (winPkOut / rOut) - gainToDb (winPkIn / rIn);   // < 0: less punch
            punchDb += 0.04f * (c - punchDb);              // about 10 s
        }
        winN = 0; winPkIn = winPkOut = 0; winSqIn = winSqOut = 0;
    }
    // ANTI-PUMP: how much the gain moves at a "breathing" rate (0.5 .. 8 Hz) while the music is sustained
    void pumpStep (float grDbNow, float level)
    {
        if (pumpInit == 0) { pumpLp1 = pumpLp2 = grDbNow; pumpInit = 1; levFast = levSlow = level; }
        const float a8 = (float) (1 - std::exp (-2 * kPi * 8 / fs)), a05 = (float) (1 - std::exp (-2 * kPi * 0.5 / fs));
        pumpLp1 += a8 * (grDbNow - pumpLp1); pumpLp2 += a05 * (grDbNow - pumpLp2);
        const float band = pumpLp1 - pumpLp2;            // the breathing part of the gain movement
        pumpPow += (float) (1 - std::exp (-1 / (1.5 * fs))) * (band * band - pumpPow);
        // sustain: the level between hits, relative to the peaks (1 = organ-like, 0 = dry drums)
        levFast = std::max (level, levFast * (float) std::exp (-1 / (0.005 * fs)));
        levSlow += (float) (1 - std::exp (-1 / (0.3 * fs))) * (level - levSlow);
        const float sus = std::clamp (levSlow / std::max (levFast, 1e-6f) * 1.6f, 0.0f, 1.0f);
        susS += (float) (1 - std::exp (-1 / (1.0 * fs))) * (sus - susS);
        pumpMetric = std::sqrt (pumpPow) * 2.8f * (0.35f + 0.65f * susS);     // ~ dB of audible swing
    }
    float noise() { rngState = rngState * 1664525u + 1013904223u; return (float) ((rngState >> 8) & 0xffff) / 32768.0f - 1.0f; }

    Settings s;
    double fs = 48000; int block = 512;
    Detector det[2];
    Biquad scHp[2]; float lastHp = -1;
    KWeight kIn[2], kOut[2];
    double inPow = 1e-6, outPow = 1e-6; float autoGainDb = 0;
    Biquad toneFilt[4]; Biquad toneSplit[4] = {}; float tonePow[4] {}; float toneLowDb = 0, toneHighDb = 0;
    Oversampler os[2]; int osFactorNow = -1, osLatency = 0;
    float dcA[2] {};
    std::vector<float> delay[2]; int dpos = 0, laLen = 96;
    float powerS = 1;
    double tempoBpm = 0, posSec = 0; bool isPlaying = false;
    float pumpLp1 = 0, pumpLp2 = 0, pumpPow = 0, levFast = 0, levSlow = 0, susS = 0, pumpMetric = 0, releaseMul = 1; int pumpInit = 0;
    float crestIn = 0, crestOut = 0, punchDb = 0, winPkIn = 0, winPkOut = 0, winSqIn = 0, winSqOut = 0; int winN = 0;
    std::vector<float> learnHist; int learnCount = 0; int lastMapIdx = -1;
    unsigned rngState = 22222u;
public:
    void prepareToneSplit() { toneSplit[0].lowpass (fs, 150); toneSplit[1].lowpass (fs, 150); toneSplit[2].highpass (fs, 5000); toneSplit[3].highpass (fs, 5000); }
};
}
