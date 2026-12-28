// T-MINUS's sound engine. Plain C++ (no JUCE), no allocation after prepare(), no look-ahead, latency 0.
//
// THRUST (0..1) drives eleven stages, each along its curve (TMinusModel.h) and scaled by its DEPTH:
//   FILTER  a high-pass that climbs (up to 20 kHz at full depth; its curve sets how late), 6 to 48 dB per octave (SLOPE) (FALL: a low-pass that closes; EXIT: both, so the band narrows)
//   ROLL    beat repeats from the audio itself, mixed under the track (9 % at 1/4 up to 18 % at 1/32): every two beats the first slice repeats
//   PITCH   how far the riser's tone glides up (up to 60 semitones); the track itself is never pitched
//   SPACE   a smooth reverb (the input smeared by all-passes, long lines, a tail of 1.2 to 4 s, no plain reflections),
//           and in the harder missions a ping-pong ECHO in time (heard, and fed into the reverb)
//   WIDTH   the sides turned up, above 150 Hz only; a negative depth narrows the build towards mono instead
//   GRIT    soft saturation, mixed in parallel under the track
//   DRY     the dry track turned down late in the build (up to 30 dB), the space keeps going
//   PHASER  the classic four-pole phaser on the track (WAVER's measured CLASSIC design), its sweep in time and speeding up with THRUST
//   FLANGER the classic flanger (0.14 to 1.9 ms, with feedback; likewise WAVER's CLASSIC) on the track, likewise
//   DIM     everything turned down with THRUST (up to 24 dB), track and room together: volume automation in the build
//   RISE    the layer T-MINUS adds: white noise panned to and fro (NOISE) and a unison sine gliding up from the KEY (TONE), each with its level,
//           filtered with the track, its level following the track's own loudness
// At the drop markers: HOLD mutes the last 1/8 or 1/4 bar before a marker; AT ZERO CUT stops everything T-MINUS adds on the
// downbeat (until THRUST comes down), WASH stops the dry sound and lets the space ring on.
// PEAK GUARD: a slow rider (60 ms down, 0.8 s back) that keeps the build's peak level at the input's, taking it from the
// added sound first so the track keeps its level (never a clipper); a rare hit it can't ride in time is caught on its own sample. LOW GUARD: nothing below 250 Hz goes to the
// space (120 Hz without it) and nothing below 150 Hz is widened.
#pragma once
#include "TMinusModel.h"
#include <array>
#include <cstdint>
#include <cstring>

namespace tminus
{
struct Svf                                         // trapezoidal state-variable filter
{
    double g = 0, k = 1.4142, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0, sHz = -1, sQ = -1, sSr = -1;
    void set (double sr, double hz, double q) { if (std::abs (hz - sHz) < 1e-12 && std::abs (q - sQ) < 1e-12 && std::abs (sr - sSr) < 1e-9) return; sHz = hz; sQ = q; sSr = sr; g = std::tan (3.14159265358979 * std::clamp (hz, 10.0, sr * 0.45) / sr); k = 1.0 / q; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void tick (double x, double& lp, double& bp, double& hp)
    { const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3; ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; lp = v2; bp = v1; hp = x - k * v1 - v2; }
    double lp (double x) { double l, b, h; tick (x, l, b, h); return l; }
    double hp (double x) { double l, b, h; tick (x, l, b, h); return h; }
    double bp (double x) { double l, b, h; tick (x, l, b, h); return b; }
    void reset() { ic1 = ic2 = 0; }
};

// FILTER's slope: a Butterworth chain (flat to the cutoff) of 6 to 48 dB per octave, for both sides; one set of
// coefficients a sample, shared by the two channels
struct Chain
{
    Svf s[2][4]; double op[2] = {}, a1 = 0, sHz = -1, sSr = -1; int n2 = 2, one = 0, sSlope = -1;
    void set (double sr, double hz, int slopeDb)
    {
        if (std::abs (hz - sHz) < 1e-12 && slopeDb == sSlope && std::abs (sr - sSr) < 1e-9) return;      // (the same coefficients: nothing to work out)
        sHz = hz; sSlope = slopeDb; sSr = sr;
        static const double q[9][4] = { {}, {}, { 0.7071 }, { 1.0 }, { 0.5412, 1.3066 }, {}, { 0.5176, 0.7071, 1.9319 }, {}, { 0.5098, 0.6013, 0.9000, 2.5629 } };
        const int order = std::clamp (slopeDb / 6, 1, 8);
        n2 = order / 2; one = order % 2;
        const double g = std::tan (3.14159265358979 * std::clamp (hz, 10.0, sr * 0.45) / sr);
        for (int k = 0; k < n2; ++k) for (int c = 0; c < 2; ++c)
        { auto& f = s[c][k]; f.g = g; f.k = 1.0 / q[order][k]; f.a1 = 1.0 / (1.0 + g * (g + f.k)); f.a2 = g * f.a1; f.a3 = g * f.a2; }
        a1 = g / (1.0 + g);
    }
    double run (int c, double x, bool high)
    {
        for (int k = 0; k < n2; ++k) x = high ? s[c][k].hp (x) : s[c][k].lp (x);
        if (one) { const double v = a1 * (x - op[c]), lp = v + op[c]; op[c] = lp + v; x = high ? x - lp : lp; }    // the odd 6 dB: one pole
        return x;
    }
    void reset() { for (auto& ch : s) for (auto& f : ch) f.reset(); op[0] = op[1] = 0; }
};

struct Settings                                    // the depths (0..1 unless said), set by the window and the presets
{
    float filter = 1, curve[11] = { 2.5f, 0, 0, -2.5f, 0, 3, -0.6f, 4, 4, 1, 1 }, dryFade = 0, dim = 0, phaser = 0, flanger = 0, noisePan = 0, noiseFilter = 1, riseStart = 0, echo = 0, detune = 1, pitch = 1, space = 0.7f, width = 0.6f, grit = 0.4f, rise = 0.6f, tone = 0.28f, noise = 0.6f;
    int rollMax = 4, echoTime = 0, toneWave = 0, slope = 24;   // slope: FILTER's, in dB per octave (6 .. 48)
      // rollMax: the fastest repeat (0 off .. 4 1/32); echoTime: 0 off, 1 1/16, 2 1/8, 3 3/16, 4 1/4; toneWave: 0 sine, 1 saw
    int key = 3;                                   // the rise layer's key: 0 C .. 11 B
    bool peakGuard = true, lowGuard = true, power = true;
};

#define TM_FLOATS(X) X(filter) X(dryFade) X(dim) X(phaser) X(flanger) X(noisePan) X(noiseFilter) X(riseStart) X(echo) X(detune) X(pitch) X(space) X(width) X(grit) X(rise) X(tone) X(noise)

struct Transport { bool has = false, playing = false; double ppq = 0, bpm = 120; int num = 4, den = 4; };

// the classic phaser's and flanger's measured constants (the same as WAVER's CLASSIC style)
namespace classic
{
inline double tri (double p) { p -= std::floor (p); return p < 0.5 ? 4 * p - 1 : 3 - 4 * p; }
inline double dryOf (double m) { return 1.0 - std::pow (std::clamp (m, 0.0, 1.0), 2.115); }
inline double wetOf (double m) { return 1.0256 * std::clamp (m, 0.0, 1.0); }
constexpr double kPhLo = 1131.2, kPhHi = 1131.2 * (1.0 + 3.14159265358979);     // FREQ 600, DEPTH 50 %
constexpr double kMinDelayMs = 0.1417, kFlSmoothMs = 21.26;
// the flanger tap's short output filter (48 kHz taps), read at the same times at other rates, its sum kept (1/0.5128 so wetOf gives the level)
inline std::vector<double> flangerKernel (double sr)
{
    static const double k[13] = { 0.0, 0.1368, 0.3221, 0.1335, -0.0226, -0.0514, -0.0211, 0.0037, 0.0082, 0.0033, -0.0006, -0.0013, -0.0005 };
    const double step = 48000.0 / sr; const int m = std::max (1, (int) std::ceil (12 / step) + 1);
    std::vector<double> out ((size_t) m, 0.0); double sum = 0, want = 0; for (double v : k) want += v;
    for (int j = 0; j < m; ++j) { const double p = j * step; const int i = (int) p; const double f = p - i; out[(size_t) j] = i + 1 < 13 ? k[i] * (1 - f) + k[i + 1] * f : (i < 13 ? k[i] * (1 - f) : 0.0); sum += out[(size_t) j]; }
    for (auto& v : out) v *= (sum != 0 ? want / sum : 1.0) / 0.5128;
    return out;
}
}


// a value that moves by the same ratio every sample, from a (the first sample) to b (the last) over n samples
struct Geo
{
    double v = 0, m = 1;
    Geo (double a, double b, int n) { if (n <= 1) { v = b; return; } v = a; m = a > 0 && b > 0 ? std::pow (b / a, 1.0 / (n - 1)) : 1.0; }
    double next() { const double r = v; v *= m; return r; }
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate; block = std::max (1, maxBlock); fdnRt = -1;
        rollLen = 1; while (rollLen < (int) (sr * 5.4)) rollLen <<= 1;      // 5.4 s: two beats at 22 BPM (and the timing runs above 20)
        rollBuf[0].assign ((size_t) rollLen, 0.0f); rollBuf[1].assign ((size_t) rollLen, 0.0f);
        static const int base[8] = { 2557, 3001, 3463, 3907, 4441, 5011, 5689, 7159 };           // 53 .. 149 ms at 48 kHz
        for (int i = 0; i < 8; ++i) { fdnLen[i] = (int) (base[i] * sr / 48000.0) + 1; fdnSize[i] = fdnLen[i] + 64; fdn[i].assign ((size_t) fdnSize[i], 0.0f); lfoRate[i] = 0.07 + 0.045 * i; }
        static const double apMs[2][6] = { { 3.1, 4.7, 7.3, 11.3, 16.9, 23.3 }, { 3.4, 5.2, 7.9, 12.1, 17.8, 24.7 } };
        for (int k = 0; k < 6; ++k) { apL[k].prepare ((int) (apMs[0][k] * sr / 1000.0)); apR[k].prepare ((int) (apMs[1][k] * sr / 1000.0)); }
        dlyLen = 1; while (dlyLen < (int) (sr * 2.5)) dlyLen <<= 1;
        dly[0].assign ((size_t) dlyLen, 0.0f); dly[1].assign ((size_t) dlyLen, 0.0f);
        flK = classic::flangerKernel (sr);
        reset();
    }
    void reset()
    {
        for (auto& b : rollBuf) std::fill (b.begin(), b.end(), 0.0f);
        clearTails();
        rollPos = 0;
        for (auto* f : { &sideLo, &sendHp[0], &sendHp[1], &noiseHp, &noiseHp2 }) f->reset();
        for (auto* c : { &hpC, &lpC, &rHpC, &rLpC, &modHp }) c->reset();
        set = target; fresh = true; gliding = false;
        xS = 0; dryG = 1; layerG = 1; holdG = 1; wetG = 1; washBoost = 0; env = 0; pkIn = pkOut = pkDry = pkWet = 0; guardG = guardW = 1; powerG = set.power ? 1 : 0;
        cutLatch = washLatch = false; lastPpq = -1; seed = 0x9E3779B9u; seed2 = 0x85EBCA6Bu; seed3 = 0xC2B2AE35u; panT = 0;
    }
    // the depths glide to new values over about 20 ms (no steps from block to block while a lane is dragged or automated);
    // the switches, menus and curves take effect at once
    void setSettings (const Settings& s)
    {
        if (fresh) { set = target = s; fresh = false; return; }
        target = s; const Settings keep = set; set = s;
        #define TM_KEEP(f) set.f = keep.f; if (target.f != set.f) gliding = true;
        TM_FLOATS (TM_KEEP)
        #undef TM_KEEP
    }
    void setMarkers (const Marker* m, int n) { nMarkers = std::clamp (n, 0, kMaxMarkers); for (int i = 0; i < nMarkers; ++i) marks[(size_t) i] = m[i]; }

    // what the window shows
    float guardDb() const { return 20.0f * std::log10 (std::max (1e-4, guardG)); }            // what the track itself is turned down
    float guardWetDb() const { return 20.0f * std::log10 (std::max (1e-4, guardW)); }         // what the added sound is turned down
    bool holding() const { return holdG < 0.5; }
    int latch() const { return cutLatch ? 1 : washLatch ? 2 : 0; }

    // thrust: 0..1 at the end of the block (the start is the last call's); mode: the next marker's (or the one just passed)
    void process (float* chL, float* chR, int n, double thrust, int mode, const Transport& tp)
    {
        if (! gliding) { run (chL, chR, n, thrust, mode, tp); return; }
        // a depth is on its way to a new value: the block in pieces of 16 samples, the depths a step nearer before each
        // (THRUST still moves in a straight line over the whole block, and the song position goes on piece by piece)
        const double x0 = xS, x1 = std::clamp (thrust, 0.0, 1.0), qps = tp.bpm / 60.0 / sr;
        for (int off = 0; off < n; off += 16)
        {
            const int m = std::min (16, n - off); const float k = (float) (1.0 - std::exp (-m / (0.02 * sr)));
            #define TM_GLIDE(f) set.f += k * (target.f - set.f);
            TM_FLOATS (TM_GLIDE)
            #undef TM_GLIDE
            Transport t = tp; t.ppq = tp.ppq + off * qps;
            run (chL + off, chR ? chR + off : nullptr, m, x0 + (x1 - x0) * (off + m) / n, mode, t);
        }
        bool near = true;      // close enough: there, and the glide rests until the next change
        #define TM_NEAR(f) near = near && std::abs (target.f - set.f) < 1e-5f;
        TM_FLOATS (TM_NEAR)
        #undef TM_NEAR
        if (near) { set = target; gliding = false; }
    }
private:
    void run (float* chL, float* chR, int n, double thrust, int mode, const Transport& tp)
    {
        int crossS = -1, crossZero = Carry;
        const double x0 = xS, x1 = std::clamp (thrust, 0.0, 1.0); xS = x1;
        const double qps = tp.bpm / 60.0 / sr;                            // quarter notes per sample
        const bool timed = tp.has && tp.playing && tp.bpm > 20;
        // the markers around this block: AT ZERO latches when the play position crosses one; HOLD before the next
        if (timed && lastPpq >= 0 && tp.ppq >= lastPpq - 1e-6 && tp.ppq - lastPpq < 4.0)
            for (int i = 0; i < nMarkers; ++i)
            {
                const auto& m = marks[(size_t) i];
                const int at = (int) std::ceil ((m.ppq - tp.ppq) / qps - 1e-6);   // the first sample at or past the marker
                if (at >= 0 && at < n && (crossS < 0 || at < crossS)) { crossS = at; crossZero = m.zero; }   // crossed in this block: latch on that very sample
            }
        // CUT ahead: the sound goes back to the dry track over the last 2 ms before the marker, so the drop itself is the track alone
        double cutPpq = -1, washPpq = -1;
        if (timed) for (int i = 0; i < nMarkers; ++i) if (marks[(size_t) i].zero == Wash && marks[(size_t) i].ppq > tp.ppq - 1e-9) { washPpq = marks[(size_t) i].ppq; break; }
        if (timed) for (int i = 0; i < nMarkers; ++i) if (marks[(size_t) i].zero == Cut && marks[(size_t) i].ppq > tp.ppq - 1e-9) { cutPpq = marks[(size_t) i].ppq; break; }
        const double cutFade = 0.002 * sr;
        if (! timed) cutLatch = washLatch = false;
        lastPpq = timed ? tp.ppq + n * qps : -1;
        if (x1 < 0.05) cutLatch = washLatch = false;                      // the automation has come down: back to normal
        if (x0 <= 0 && x1 <= 0 && ! atRest)                                // THRUST rests at 0: nothing rings on, and the guard starts afresh
        { clearTails(); layerG = 1; wetG = 1; guardG = guardW = 1; pkOut = pkDry = pkIn; pkWet = 0; atRest = true; }
        if (x1 > 0) atRest = false;
        int holdIdx = -1; double holdLen = 0;
        if (timed) for (int i = 0; i < nMarkers; ++i) if (marks[(size_t) i].ppq > tp.ppq - 1e-9 && marks[(size_t) i].hold != HoldOff) { holdIdx = i; break; }
        if (holdIdx >= 0) { const double bar = std::max (0.25, tp.num * 4.0 / std::max (1, tp.den)); holdLen = bar * (marks[(size_t) holdIdx].hold == HoldEighth ? 0.125 : 0.25); }

        const double kSmooth = 1.0 - std::exp (-1.0 / (0.003 * sr)), kHold = 1.0 - std::exp (-1.0 / (0.001 * sr)), kSlow = 1.0 - std::exp (-1.0 / (0.05 * sr));
        const double kEnv = 1.0 - std::exp (-1.0 / (1.5 * sr));
        const double rate[5] = { 0, 1.0, 0.5, 0.25, 0.125 };
        const bool fall = mode == Fall, exitM = mode == Exit;
        // the stages at the block's ends (linear in between)
        Shape shape; for (int i = 0; i < kStages; ++i) shape.k[i] = set.curve[i]; shape.riseStart = set.riseStart;
        auto stages = [&] (double x, double* v) { for (int i = 0; i < kStages; ++i) v[i] = stageCurve (i, x, shape); };
        double v0[kStages], v1[kStages]; stages (cutLatch ? 0.0 : x0, v0); stages (cutLatch ? 0.0 : x1, v1);
        const int rollIdx = std::min (set.rollMax, rollStep (x1));
        const double L = rate[std::clamp (cutLatch || washLatch || exitM ? 0 : rollIdx, 0, 4)];
        const double L0 = std::clamp (cutLatch || washLatch || exitM ? 0 : rollIdx, 0, 4);
        const double guardFastRate = 1.0 - std::exp (-1.0 / (0.005 * sr)), slowAtt = 1.0 - std::exp (-1.0 / (0.06 * sr)), slowRel = 1.0 - std::exp (-1.0 / (0.8 * sr)), pkRel = 1.0 - std::exp (-1.0 / (2.0 * sr));
        const double tonic = 65.406 * std::pow (2.0, std::clamp (set.key, 0, 11) / 12.0);        // C2 .. B2
        // the stages move in a straight line through the block, so every frequency and gain made from them by a power moves by
        // the same ratio each sample: worked out once here, then a multiply a sample in place of a pow
        const double fd0 = set.filter * v0[0], fd1 = set.filter * v1[0];
        Geo hpHzG (filterHz (fd0, exitM), filterHz (fd1, exitM), n), lpHzG (20000.0 * std::pow (fall ? 0.03 : 0.25, fd0), 20000.0 * std::pow (fall ? 0.03 : 0.25, fd1), n);
        const double nFollow = std::clamp ((double) set.noiseFilter, 0.0, 1.0);   // NOISE FILTER: how far the riser follows FILTER
        Geo rHpG (20.0 * std::pow (hpHzG.v / 20.0, nFollow), 20.0 * std::pow (filterHz (fd1, exitM) / 20.0, nFollow), n);
        Geo rLpG (20000.0 * std::pow (lpHzG.v / 20000.0, nFollow), 20000.0 * std::pow (20000.0 * std::pow (fall ? 0.03 : 0.25, fd1) / 20000.0, nFollow), n);
        auto dbG = [] (double db) { return std::pow (10.0, db / 20.0); };
        Geo gritG (dbG (12.0 * set.grit * v0[5]), dbG (12.0 * set.grit * v1[5]), n);
        Geo dryG2 (dbG (-kDryFadeDb * set.dryFade * v0[7]), dbG (-kDryFadeDb * set.dryFade * v1[7]), n), dimG (dbG (-kDimDb * set.dim * v0[8]), dbG (-kDimDb * set.dim * v1[8]), n);
        Geo riseG (dbG (-24 + 24 * set.rise * v0[6]), dbG (-24 + 24 * set.rise * v1[6]), n);
        Geo toneG (tonic * 4.0 * std::pow (2.0, 60.0 * set.pitch * v0[2] / 12.0), tonic * 4.0 * std::pow (2.0, 60.0 * set.pitch * v1[2] / 12.0), n);
        double voiceMul[7]; { const double spread = std::clamp ((double) set.detune, 0.0, 1.0); for (int k = 0; k < 7; ++k) voiceMul[k] = std::pow (2.0, (k - 3) * 6.0 * spread / 1200.0); }
        for (int s = 0; s < n; ++s)
        {
            const double a = n > 1 ? (double) s / (n - 1) : 1.0;
            double v[kStages]; for (int i = 0; i < kStages; ++i) v[i] = v0[i] + a * (v1[i] - v0[i]);
            const double hpHzNow = hpHzG.next(), lpHzNow = lpHzG.next(), rHpNow = rHpG.next(), rLpNow = rLpG.next(), driveNow = gritG.next(),
                         dryGNow = dryG2.next(), dimGNow = dimG.next(), riseGNow = riseG.next(), toneHzNow = toneG.next();
            const double inL = chL[s], inR = chR ? chR[s] : inL;
            // the track's loudness (for the rise layer) and its peaks (for the guard)
            env += kEnv * (0.5 * (inL * inL + inR * inR) - env);
            const double pIn = std::max (std::abs (inL), std::abs (inR)); pkIn = pIn > pkIn ? pIn : pkIn + pkRel * (pIn - pkIn);
            // HOLD and the latches
            const double ppq = tp.ppq + s * qps;
            if (s == crossS && x1 >= 0.05)
            {
                cutLatch = crossZero == Cut; washLatch = crossZero == Wash;
                if (cutLatch) { clearTails(); for (auto* f : { &sendHp[0], &sendHp[1] }) f->reset(); for (auto* c : { &hpC, &lpC }) c->reset(); layerG = 0; wetG = 0; }
                if (cutLatch || washLatch) { pkOut = pkDry = pkIn; guardFast = (int) (0.05 * sr); }      // (the guard starts afresh, quickly)
            }
            bool hold = false;
            if (holdIdx >= 0) { const double left = marks[(size_t) holdIdx].ppq - ppq; hold = left > 0 && left <= holdLen; }
            holdG += kHold * ((hold ? 0.0 : 1.0) - holdG);
            dryG += kSmooth * ((washLatch ? 0.0 : 1.0) - dryG);
            layerG += kSlow * ((washLatch || cutLatch ? 0.0 : 1.0) - layerG);
            wetG += kSmooth * ((cutLatch ? 0.0 : 1.0) - wetG);
            double l = inL * dryG, r = inR * dryG;
            // ROLL: within each two beats, the first slice of length L repeats (read from the past: no look-ahead)
            rollBuf[0][(size_t) rollPos] = (float) l; rollBuf[1][(size_t) rollPos] = (float) r;
            if (timed && L > 0)
            {
                const double cell = 2.0, q = ppq - std::floor (ppq / cell) * cell, qr = std::fmod (q, L);
                const double back = (q - qr) / qps;
                if (back >= 1.0 && back < rollLen - 2)
                {
                    const double fade = std::min (1.0, std::min (qr, L - qr) / (0.004 / (60.0 / tp.bpm)));   // 4 ms at each seam
                    const double rp = rollPos - back; int i0 = (int) std::floor (rp); const double fr = rp - i0;
                    auto rd = [&] (int c) { const auto& b = rollBuf[(size_t) c]; return (1 - fr) * b[(size_t) (i0 & (rollLen - 1))] + fr * b[(size_t) ((i0 + 1) & (rollLen - 1))]; };
                    const double wet = (0.06 + 0.03 * L0) * fade;      // 9 % at 1/4 .. 18 % at 1/32: always under the track
                    l = l * (1 - wet) + rd (0) * wet; r = r * (1 - wet) + rd (1) * wet;
                }
            }
            rollPos = (rollPos + 1) & (rollLen - 1);
            const double preL = l, preR = r;          // (before FILTER: what a WASH throws into the space)
            // FILTER: BUILD a high-pass that climbs, FALL a low-pass that closes, EXIT both (the riser gets the same, below)
            double hpHz = 0, lpHz = 0;
            {
                const double f = set.filter * v[0];
                if (! fall && f > 1e-4)
                {
                    const double hz = hpHzNow; hpHz = hz;
                    hpC.set (sr, hz, set.slope); l = hpC.run (0, l, true); r = hpC.run (1, r, true);
                }
                if ((fall || exitM) && f > 1e-4)
                {
                    const double hz = lpHzNow; lpHz = hz;
                    lpC.set (sr, hz, set.slope); l = lpC.run (0, l, false); r = lpC.run (1, r, false);
                }
            }
            // GRIT
            {
                const double gdepth = set.grit * v[5];
                if (gdepth > 1e-4)
                {
                    const double drive = driveNow, mix = 0.4 * gdepth;      // parallel: the track stays underneath
                    l = l + mix * (std::tanh (l * drive) / drive - l); r = r + mix * (std::tanh (r * drive) / drive - r);
                }
            }
            // PHASER and FLANGER: on the track (above 150 Hz with LOW GUARD, so the lows stay whole), their sweep speeding
            // up with THRUST, in time with the song (two beats a sweep at the start, half a beat at the top)
            {
                const double ph = set.phaser * v[9], fl = set.flanger * v[10];
                if (ph > 1e-4 || fl > 1e-4)
                {
                    double lo[2] = { 0, 0 }, hi[2] = { l, r };
                    if (set.lowGuard) { modHp.set (sr, 150, 24); for (int c = 0; c < 2; ++c) { hi[c] = modHp.run (c, c ? r : l, true); lo[c] = (c ? r : l) - hi[c]; } }   // (untouched, the two add back up to the track exactly)
                    const double bps = (timed || tp.bpm > 20 ? tp.bpm : 120.0) / 60.0;
                    // the classic phaser (the same measured design as WAVER's CLASSIC style): four poles, each two identical
                    // first-order all-passes, the stage frequency moving in a straight line in Hz from 1131 Hz up two octaves
                    // (FREQ 600, DEPTH 50 %), a triangle LFO; the amount is the classic MIX up to 50 %, with feedback
                    if (ph > 1e-4)
                    {
                        phPh += bps * (0.5 + 1.5 * ph) / sr; phPh -= std::floor (phPh);
                        const double m = 0.5 * ph, dry = classic::dryOf (m), wet = classic::wetOf (m), fb = 0.99 * 0.5 * ph;
                        for (int c = 0; c < 2; ++c)
                        {
                            const double lfo = 0.5 + 0.5 * classic::tri (phPh + 0.25 * c);                  // the sides a quarter apart
                            const double f = classic::kPhLo + (classic::kPhHi - classic::kPhLo) * lfo, t = 3.14159265358979 * f / sr, a = (t - 1) / (t + 1);
                            double x = hi[c] + fb * phFb[c];
                            for (int k = 0; k < 8; ++k) { const double y = a * x + phZ[c][k]; phZ[c][k] = x - a * y; x = y; }
                            phFb[c] = x;
                            hi[c] = dry * hi[c] + wet * x;
                        }
                    }
                    // the classic flanger (likewise): from 0.14 ms up by 1.75 ms, the delay following the triangle LFO through a
                    // 21 ms smoothing, feedback from a tap read 2 samples (at 48 kHz) shorter, the tap through its short fixed filter
                    if (fl > 1e-4)
                    {
                        flPh += bps * (0.25 + 0.75 * fl) / sr; flPh -= std::floor (flPh);
                        const double m = 0.5 * fl, dry = classic::dryOf (m), wet = classic::wetOf (m), fb = 0.99 * 0.55 * fl;
                        const double sm = std::exp (-1.0 / (classic::kFlSmoothMs * 0.001 * sr)), off = 2.0 * sr / 48000.0;
                        const int nk = (int) flK.size();
                        for (int c = 0; c < 2; ++c)
                        {
                            const double lfo = 0.5 + 0.5 * classic::tri (flPh + 0.25 * c);
                            const double d = (classic::kMinDelayMs + 1.75 * lfo) * 0.001 * sr;
                            flSm[c] = flSm[c] < 0 ? d : sm * flSm[c] + (1 - sm) * d;
                            auto& b = flBuf[(size_t) c];
                            b[(size_t) (flPos & 2047)] = (float) (hi[c] + fb * flPrev[c]);
                            const double rp = flPos - std::max (1.0, flSm[c] - off); const int i0 = (int) std::floor (rp); const double f = rp - i0;
                            const double xm = b[(size_t) ((i0 - 1) & 2047)], x0 = b[(size_t) (i0 & 2047)], x1 = b[(size_t) ((i0 + 1) & 2047)], x2 = b[(size_t) ((i0 + 2) & 2047)];
                            const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
                            const double tap = ((c3 * f + c2) * f + c1) * f + x0;
                            flPrev[c] = tap; flTap[c][flTapPos & 63] = tap;
                            double w = 0; for (int j = 0; j < nk; ++j) w += flK[(size_t) j] * flTap[c][(flTapPos - j) & 63];
                            hi[c] = dry * hi[c] + wet * w;
                        }
                        flPos = (flPos + 1) & 2047; ++flTapPos;
                    }
                    l = lo[0] + hi[0]; r = lo[1] + hi[1];
                }
            }
            // WIDTH: above 0 the sides turned up (above 150 Hz); below 0 the build narrows towards mono (all of it)
            {
                const double wdepth = set.width * v[4];
                double m = 0.5 * (l + r), sd = 0.5 * (l - r);
                double sl, sb, sh; sideLo.set (sr, 150, 0.707); sideLo.tick (sd, sl, sb, sh);
                sd = wdepth >= 0 ? sl + (sd - sl) * (1.0 + 0.5 * wdepth) : sd * (1.0 + wdepth);
                l = m + sd; r = m - sd;
            }
            // SPACE: the sends, the reverb and the delay
            double wl = 0, wr = 0;
            {
                // WASH: over the last bar before a WASH marker the space and the echo are thrown harder, so the drop is left
                // ringing: after the marker the echo keeps repeating and the reverb's tail grows long
                const double throwAmt = washPpq >= 0 && ! washLatch ? std::clamp (1.0 - (washPpq - ppq) / 4.0, 0.0, 1.0) : 0.0;
                washBoost += kSlow * ((washLatch ? 1.0 : 0.0) - washBoost);
                const double sdepth = set.space * v[3] * (exitM ? 1.4 : 1.0) * (washLatch ? 0.0 : 1.0) * (1.0 + kWashThrow * throwAmt);
                const double fromPre = 0.7 * throwAmt;     // the throw takes the sound from before FILTER, so even a thin top still rings
                double sL = (l + fromPre * (preL - l)) * sdepth * kSend, sR = (r + fromPre * (preR - r)) * sdepth * kSend;
                sendHp[0].set (sr, set.lowGuard ? 250 : 120, 0.707); sendHp[1].set (sr, set.lowGuard ? 250 : 120, 0.707); sL = sendHp[0].hp (sL); sR = sendHp[1].hp (sR);   // the space stays out of the lows
                // the echo (ECHO TIME, off in most missions): ping-pong, heard at ECHO's level and fed into the reverb too
                static const double beats[] = { 0, 0.25, 0.5, 0.75, 1.0 };
                const int et0 = std::clamp (set.echoTime, 0, 4);
                const bool echoOn = et0 > 0 || throwAmt > 0 || washLatch;
                const int et = et0 > 0 ? et0 : 3;                    // (a WASH without its own echo rings in dotted eighths)
                const double dt = (timed || tp.bpm > 20 ? beats[std::max (1, et)] * 60.0 / tp.bpm : 0.28) * sr;
                const double rp = dlyPos - std::clamp (dt, 1.0, (double) dlyLen - 2); int i0 = (int) std::floor (rp); const double fr = rp - i0;
                auto rd = [&] (int c) { const auto& b = dly[(size_t) c]; return (1 - fr) * b[(size_t) (i0 & (dlyLen - 1))] + fr * b[(size_t) ((i0 + 1) & (dlyLen - 1))]; };
                const double dl = rd (0), dr = rd (1);
                const double eIn = echoOn ? 0.5 * (sL + sR) : 0.0, fb = washLatch ? 0.65 : 0.6;
                dly[0][(size_t) dlyPos] = (float) (eIn + dr * fb); dly[1][(size_t) dlyPos] = (float) (dl * fb);
                dlyPos = (dlyPos + 1) & (dlyLen - 1);
                const double echoLevel = std::max ((double) set.echo, kWashEcho * std::max (throwAmt, washBoost));
                wl += echoLevel * dl; wr += echoLevel * dr;
                // the reverb's input is smeared first by six all-passes a side (3 to 25 ms), so no single reflection is heard
                double inL = sL + 0.5 * dl, inR = sR + 0.5 * dr;
                for (int k = 0; k < 6; ++k) { inL = apL[k].tick (inL); inR = apR[k].tick (inR); }
                wl += kEarly * inL; wr += kEarly * inR;      // the smeared send itself: the room answers at once, not only as the tail builds
                // the reverb: 8 long lines (53..149 ms), a Hadamard mix, damped; its tail grows with SPACE (1.2 .. 4 s)
                const double sv = std::clamp (set.space * v[3] * (exitM ? 1.4 : 1.0), 0.0, 1.0), rt = std::max (1.2 + 2.8 * sv, kWashTail * washBoost);
                double o[8];
                for (int i = 0; i < 8; ++i)
                {
                    lfoPh[i] += lfoRate[i] / sr; lfoPh[i] -= std::floor (lfoPh[i]);
                    const double back = fdnLen[i];          // (no movement: moving lines made the wash's level waver)
                    const double rp2 = fdnPos[i] - back + fdnSize[i]; const int j0 = (int) std::floor (rp2); const double f2 = rp2 - j0;
                    const auto& b = fdn[(size_t) i]; o[i] = (1 - f2) * b[(size_t) (j0 % fdnSize[i])] + f2 * b[(size_t) ((j0 + 1) % fdnSize[i])];
                }
                double h[8]; std::memcpy (h, o, sizeof (h));
                for (int len = 1; len < 8; len <<= 1) for (int i = 0; i < 8; i += 2 * len) for (int j = i; j < i + len; ++j) { const double p = h[j], q2 = h[j + len]; h[j] = p + q2; h[j + len] = p - q2; }
                for (int i = 0; i < 8; ++i)
                {
                    if (i == 0 && std::abs (rt - fdnRt) > 2e-5 * rt) { fdnRt = rt; for (int j = 0; j < 8; ++j) fdnG[j] = std::pow (10.0, -3.0 * fdnLen[j] / (rt * sr)); }   // (only when the tail's length moves by more than 0.002 %)
                    const double g = fdnG[i];
                    damp[i] += 0.45 * (h[i] * 0.35355339 * g - damp[i]);
                    fdn[(size_t) i][(size_t) fdnPos[i]] = (float) (damp[i] + (i % 2 ? inR : inL) * 0.5);
                    fdnPos[i] = (fdnPos[i] + 1) % fdnSize[i];
                }
                { const double rg = 0.35 * (1.0 + 0.5 * washBoost); wl += rg * (o[0] - o[2] + o[4] - o[6] + o[1] - o[5]); wr += rg * (o[1] - o[3] + o[5] - o[7] + o[2] - o[6]); }   // (WASH: the tail a little louder)
            }
            // DRY: the track itself turned down late in the build (the space was sent before, so it keeps its level)
            { const double dv = set.dryFade * v[7]; if (dv > 1e-5) { const double g = dryGNow; l *= g; r *= g; } }
            const double dryL = l, dryR = r;                                   // the track's part; all that follows is added on top
            l += wl * wetG; r += wr * wetG;
            // RISE: white noise, mostly in the middle and panned to and fro (every quarter note), with a quiet tone gliding up
            // PITCH semitones inside it (TONE); both go through the same FILTER as the track, so the riser thins out with it
            {
                const double lv = set.rise * v[6];
                if (lv > 1e-4)
                {
                    auto rnd = [] (uint32_t& z) { z ^= z << 13; z ^= z >> 17; z ^= z << 5; return (double) (int32_t) z / 2147483648.0; };
                    const double n0 = rnd (seed), n1 = rnd (seed2), n2 = rnd (seed3);
                    noiseHp.set (sr, 120, 0.707); noiseHp2.set (sr, 120, 0.707);
                    double aL = noiseHp.hp (n0 + 0.38 * n1), aR = noiseHp2.hp (n0 + 0.38 * n2);
                    const double panPhase = timed ? ppq : (panT += (tp.bpm > 20 ? tp.bpm / 60.0 : 2.0) / sr);   // one swing a quarter note, on the beat while playing
                    const double pos = std::clamp ((double) set.noisePan, 0.0, 1.0) * std::sin (6.283185307 * (panPhase - std::floor (panPhase)));   // -1 left .. 1 right
                    const double ang = (pos + 1.0) * 0.78539816;                // equal power; 30 % swings about 4 dB, 100 % all the way
                    aL *= std::cos (ang) * 1.41421356 * 0.55; aR *= std::sin (ang) * 1.41421356 * 0.55;
                    const double toneHz = toneHzNow;    // from the key's 4th octave up (FALL: down as THRUST is)
                    // seven voices, a sine or a saw, spread by DETUNE (100 %: +-18 cents, like a unison synth; 0: one steady voice,
                    // no beating). It sounds pitched, which the noise alone can't
                    const bool saw = set.toneWave == 1; const double spread = std::clamp ((double) set.detune, 0.0, 1.0);
                    auto voice = [&] (int k, double hz)
                    {
                        const double dt = std::min (hz, sr * 0.45) / sr;
                        tonePh[k] += dt; tonePh[k] -= std::floor (tonePh[k]);
                        if (! saw) return std::sin (6.283185307 * tonePh[k]);
                        const double p = tonePh[k]; double v2 = 2.0 * p - 1.0;                        // a saw, its jump smoothed (polyBLEP)
                        if (p < dt) { const double q = p / dt; v2 -= q + q - q * q - 1.0; }
                        else if (p > 1.0 - dt) { const double q = (p - 1.0) / dt; v2 -= q * q + q + q + 1.0; }
                        return v2 * 1.2247;                                                            // (the saw at the sine's loudness)
                    };
                    double t = 0;
                    if (spread < 1e-3) t = voice (0, toneHz) * 2.6458;
                    else for (int k = 0; k < 7; ++k) t += voice (k, toneHz * voiceMul[k]);
                    t *= 0.8 / 2.6458 * set.tone * set.tone * (1 - 0.3 * v[2]);      // TONE (squared: 28 % is about 19 dB under full noise, 100 % about 4 dB over it; a little quieter as it climbs)
                    double rl = t + aL * set.noise, rr = t + aR * set.noise;
                    const double rHp = hpHz > 0 ? rHpNow : 0, rLp = lpHz > 0 ? rLpNow : 0;     // (NOISE FILTER: how far the riser follows FILTER)
                    if (rHp > 20.5) { rHpC.set (sr, rHp, set.slope); rl = rHpC.run (0, rl, true); rr = rHpC.run (1, rr, true); }
                    if (rLp > 0 && rLp < 19900) { rLpC.set (sr, rLp, set.slope); rl = rLpC.run (0, rl, false); rr = rLpC.run (1, rr, false); }
                    const double lvG = std::sqrt (env + 1e-9) * 2.0 * riseGNow * layerG;
                    l += rl * lvG; r += rr * lvG;
                }
            }
            // PEAK GUARD, DIM, POWER, CUT and HOLD
            const double wetL = l - dryL, wetR = r - dryR;
            auto follow = [&] (double& pk, double v) { pk = v > pk ? v : pk + pkRel * (v - pk); };
            follow (pkOut, std::max (std::abs (l), std::abs (r))); follow (pkDry, std::max (std::abs (dryL), std::abs (dryR))); follow (pkWet, std::max (std::abs (wetL), std::abs (wetR)));
            // PEAK GUARD rides the levels slowly, from the peaks of the last two seconds. It lowers everything together, the
            // track and the room alike, by up to 6 dB, so the room keeps its place against the track; only past that does it
            // take from the added sound alone (never below -18 dB). The track's own overshoot (GRIT, WIDTH, the filter) always
            // comes off everything. Slow on purpose: a guard that grabs every hit makes the build pump, or makes the room vanish when a louder part starts.
            const bool on = set.peakGuard && pkIn > 1e-6;
            const double pkLim = pkIn * kGuardRoom;
            double want = 1.0, wantW = 1.0;
            if (on)
            {
                if (pkOut > pkLim) want = std::max (kShareAll, pkLim / pkOut);
                if (pkDry > pkLim) want = std::min (want, std::max (0.25, pkLim / pkDry));
                const double left = pkOut * want - pkLim;
                if (left > 0) wantW = std::clamp (1.0 - left / std::max (pkWet * want, 1e-9), kWetFloor, 1.0);
            }
            guardW += (wantW < guardW ? slowAtt : slowRel) * (wantW - guardW);
            guardG += (want < guardG ? slowAtt : (guardFast > 0 ? guardFastRate : slowRel)) * (want - guardG);
            if (guardFast > 0) --guardFast;
            if (on)                                  // a last catch for the rare hit that would still pass the input's peak
                for (int c = 0; c < 2; ++c)
                {
                    const double y = ((c ? dryR : dryL) + (c ? wetR : wetL) * guardW) * guardG;
                    if (std::abs (y) > pkIn) guardG = std::max (0.25, guardG * pkIn / std::abs (y));          // everything together, so the room keeps its place
                }
            l = (dryL + wetL * guardW) * guardG; r = (dryR + wetR * guardW) * guardG;
            // DIM: the whole build turned down with THRUST (track and room together), as volume automation would
            { const double dv = set.dim * v[8]; if (dv > 1e-5) { const double g = dimGNow; l *= g; r *= g; } }
            powerG += kSmooth * ((set.power ? 1.0 : 0.0) - powerG);
            // CUT: from the marker's sample on, the output is the input, exactly (nothing T-MINUS made carries into the drop)
            // THRUST at 0: 100 % dry (the last half percent of THRUST fades the effects out, so nothing clicks)
            double k = powerG * std::clamp ((x0 + a * (x1 - x0)) / 0.005, 0.0, 1.0);
            if (cutLatch) k = 0;
            else if (cutPpq >= 0) k *= std::clamp ((cutPpq - ppq) / qps / cutFade, 0.0, 1.0);
            const double oL = (inL + k * (l - inL)) * holdG, oR = (inR + k * (r - inR)) * holdG;      // HOLD silences whichever it is
            chL[s] = (float) oL; if (chR) chR[s] = (float) oR;
        }
        // a last safety: if anything went non-finite (bad input that got past the host's cleaning), the block goes silent
        // and every state starts afresh, so it can't stay stuck in the filters and the reverb
        if (! std::isfinite (env) || ! std::isfinite (pkOut) || ! std::isfinite (guardG) || ! std::isfinite ((double) chL[n - 1]) || (chR && ! std::isfinite ((double) chR[n - 1])))
        {
            for (int s = 0; s < n; ++s) { chL[s] = 0; if (chR) chR[s] = 0; }
            reset();
        }
    }
    void clearTails() { for (auto& b : flBuf) std::fill (b.begin(), b.end(), 0.0f); for (auto& c : phZ) for (auto& z : c) z = 0; phFb[0] = phFb[1] = 0; flSm[0] = flSm[1] = -1; flPrev[0] = flPrev[1] = 0; for (auto& c : flTap) for (auto& z : c) z = 0; for (auto& b : fdn) std::fill (b.begin(), b.end(), 0.0f); for (auto& a : apL) a.clear(); for (auto& a : apR) a.clear(); for (auto& b : dly) std::fill (b.begin(), b.end(), 0.0f); for (auto& d : damp) d = 0; for (auto& p : fdnPos) p = 0; dlyPos = 0; }

private:
    Settings set, target; bool fresh = true, gliding = false; double sr = 48000; int block = 512;
    std::array<std::vector<float>, 2> rollBuf, dly; int rollLen = 1, rollPos = 0, dlyLen = 1, dlyPos = 0;
    std::array<std::vector<float>, 8> fdn; int fdnLen[8] = {}, fdnSize[8] = {}, fdnPos[8] = {}; double damp[8] = {}, lfoPh[8] = {}, lfoRate[8] = {}, fdnG[8] = {}, fdnRt = -1;
    struct Allpass { std::vector<float> b; int n = 1, p = 0; void prepare (int len) { n = std::max (1, len); b.assign ((size_t) n, 0.0f); p = 0; }
                     double tick (double x) { const double d = b[(size_t) p], y = d - 0.7 * x; b[(size_t) p] = (float) (x + 0.7 * y); p = (p + 1) % n; return y; } void clear() { std::fill (b.begin(), b.end(), 0.0f); p = 0; } };
    Allpass apL[6], apR[6];
    Svf sideLo, sendHp[2], noiseHp, noiseHp2; Chain hpC, lpC, rHpC, rLpC, modHp;
    double phPh = 0, flPh = 0, phZ[2][8] = {}, phFb[2] = {}, flSm[2] = { -1, -1 }, flPrev[2] = {}, flTap[2][64] = {}; unsigned flTapPos = 0; std::vector<double> flK; std::array<std::vector<float>, 2> flBuf { std::vector<float> (2048, 0.0f), std::vector<float> (2048, 0.0f) }; int flPos = 0;
    double xS = 0, dryG = 1, layerG = 1, holdG = 1, wetG = 1, env = 0, pkIn = 0, pkOut = 0, pkDry = 0, pkWet = 0, guardG = 1, guardW = 1, powerG = 1, washBoost = 0, lastPpq = -1;
    int guardFast = 0; bool cutLatch = false, washLatch = false, atRest = false; uint32_t seed = 0x9E3779B9u, seed2 = 0x85EBCA6Bu, seed3 = 0xC2B2AE35u; double tonePh[7] = { 0, 0.31, 0.77, 0.12, 0.58, 0.93, 0.44 }, panT = 0;
    std::array<Marker, kMaxMarkers> marks {}; int nMarkers = 0;
};
}
