#pragma once
// BRUNT: a transient shaper you draw.
// A line says how many dB louder or quieter the sound is at each moment after a hit starts (0 to 300 ms). There is
// one line for the whole sound, or two: one for the low end and one for the top. The sound is never cut into bands;
// the two lines are the gains of a low shelf and a high shelf that move with them. The engine finds the hits, looks
// 2 ms ahead so the line is already in place when the hit arrives, and plays the sound through it. PUNCH (low end held
// up and saturated) and AIR (a top-end lift that favours dull hits) are HAZMAT's. The last 48 hits are kept, unshaped,
// so the window can show one and redraw it through the same code whenever a line or a knob moves.
// No JUCE in here, no allocation in process().
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tw
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kSpanMs = 300.0, kPreMs = 10.0, kAheadMs = 2.0;
constexpr int kMaxPts = 8, kSlots = 48, kCapLen = 14912;            // 310 ms at up to 48 kHz
enum Hits { hitsAll, hitsLoud, hitsQuiet };
enum Clip { clipOff, clipSoft, clipHard };
enum Solo { soloNone, soloHits, soloTails, soloLow, soloHigh };
enum Trigger { trigFull, trigLow, trigHigh, trigExt };

inline double dbToGain (double db) { return std::exp (db * 0.11512925464970229); }                        // (exp is far cheaper than pow)
inline double gainToDb (double g) { return 8.685889638065037 * std::log (std::max (g, 1.0e-9)); }

struct Point { float ms = 0, db = 0; };
// a band's line: gain against time since the hit started
struct Line
{
    int n = 2; Point p[kMaxPts] = { { 0, 0 }, { 300, 0 } };
    // ms < 0: the 2 ms before the hit, where the gain glides to the line's start. Past the last dot it returns to 0 dB in 40 ms.
    double at (double ms) const
    {
        if (ms <= p[0].ms) return ms >= 0 ? p[0].db : p[0].db * std::clamp (1.0 + ms / kAheadMs, 0.0, 1.0);
        for (int i = 1; i < n; ++i) if (ms <= p[i].ms) { const double w = p[i].ms - p[i - 1].ms; return w <= 0 ? p[i].db : p[i - 1].db + (p[i].db - p[i - 1].db) * (ms - p[i - 1].ms) / w; }
        return p[n - 1].db * std::clamp (1.0 - (ms - p[n - 1].ms) / 40.0, 0.0, 1.0);
    }
    bool flat() const { for (int i = 0; i < n; ++i) if (std::abs (p[i].db) > 0.01f) return false; return true; }
    void set (std::initializer_list<Point> pts) { n = 0; for (auto& q : pts) if (n < kMaxPts) p[n++] = q; }
};

struct Settings
{
    Line low, high;
    Line full;                   // SPLIT OFF: the one line for the whole sound
    bool split = true;           // two lines. The sound is never cut into bands: the low line is the gain of a low shelf and the high
                                 // line the gain of a high shelf, both at splitHz, moving with the lines (as a dynamic equaliser
                                 // works). Nothing drawn: the output is the input, exactly. Equal lines: a plain level change.
                                 // Off: one line (`full`) for the whole sound, and PUNCH works on the whole sound.
                                 // (A conventional 24 dB/oct crossover was tried and removed: it kept the lines no further apart
                                 // and let the low end out some 2.5 ms late at 180 Hz. See MANUAL-NOTES.md.)
    double splitHz = 180, sense = 0.6, punch = 0, air = 0, mix = 1, outDb = 0, ceilingDb = -0.3;
    int hits = hitsAll, clip = clipSoft, solo = soloNone; bool delta = false;
    int trigger = trigFull;      // what a hit is found in: the whole sound, one band, or the sidechain input
    bool ahead = true;           // look 2 ms ahead (off: no latency, and the very front of a hit is shaped a moment late)
    bool match = false;          // the result as loud as the unshaped sound, measured over the last seconds
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void lowpass (double fs, double f, double q = 0.70710678) { const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al; b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
    void highpass (double fs, double f, double q = 0.70710678) { const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al; b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
};
// 24 dB/oct Linkwitz-Riley split: low + high is the input with only its phase turned
struct LR4
{
    Biquad l1, l2, h1, h2;
    void set (double fs, double f) { auto keep = [] (Biquad& b, const Biquad& was) { b.z1 = was.z1; b.z2 = was.z2; }; const auto a = l1, b = l2, c = h1, d = h2; l1.lowpass (fs, f); l2 = l1; h1.highpass (fs, f); h2 = h1; keep (l1, a); keep (l2, b); keep (h1, c); keep (h2, d); }
    inline void split (double x, double& lo, double& hi) { lo = l2.process (l1.process (x)); hi = h2.process (h1.process (x)); }
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
};

// PUNCH (HAZMAT's FAT): hold the band up to its own hit peak and saturate it there. amount 0..1
struct Fatten
{
    double env = 0, P = 1e-5, aE = 0.98, rE = 0.999, rP = 0.9999;
    double forAmount = -1, T = 0, R = 1, mk = 0, d = 0, invTd = 1;      // worked out again only when the knob moves
    void prepare (double fs) { aE = std::exp (-1.0 / (0.001 * fs)); rE = std::exp (-1.0 / (0.060 * fs)); rP = std::exp (-1.0 / (1.5 * fs)); reset(); }
    void reset() { env = 0; P = 1e-5; }
    inline void process (double* v, int nc, double amount)
    {
        const double a = nc > 1 ? std::max (std::abs (v[0]), std::abs (v[1])) : std::abs (v[0]);
        P = a > P ? a : std::max (rP * P, 1e-5);
        env = a > env ? aE * env + (1 - aE) * a : rE * env + (1 - rE) * a;
        if (amount < 1e-4) return;
        if (amount != forAmount) { forAmount = amount; T = 16.0 * amount; R = 1.0 + 2.0 * amount; mk = T * (1.0 - 1.0 / R); d = 2.5 * amount; invTd = 1.0 / std::tanh (d); }
        const double rel = gainToDb (std::max (env, 1e-9) / P), over = rel + T, gDb = mk - (over > 0 ? over * (1.0 - 1.0 / R) : 0.0);
        const double w = std::clamp ((rel + 66.0) / 12.0, 0.0, 1.0), g = dbToGain (gDb) / P;
        for (int c = 0; c < nc; ++c) { const double y = P * std::tanh (d * v[c] * g) * invTd; v[c] += w * (y - v[c]); }
    }
};
// AIR (HAZMAT's): two high bands added on top, each held back as it gets loud, so dull hits and quiet tails get the most
struct Air
{
    Biquad hi[2], mid[2]; double envH = 0, envM = 0, att = 0.98, rel = 0.9995; bool on = false;
    void prepare (double fs) { for (int c = 0; c < 2; ++c) { hi[c].highpass (fs, 9000); mid[c].highpass (fs, 3500); hi[c].reset(); mid[c].reset(); } att = std::exp (-1.0 / (0.001 * fs)); rel = std::exp (-1.0 / (0.040 * fs)); envH = envM = 0; }
    static inline double gainDb (double env, double maxDb, double threshDb, double slope) { const double db = 4.342944819032518 * std::log (env + 1e-20); double g = maxDb - 0.15 * (std::max (db, -90.0) + 60.0); if (db > threshDb) g -= slope * (db - threshDb); return std::min (g, maxDb + 12.0); }
    // v: the whole sound, in place. Returns nothing; added[c] gets what was added
    inline void process (double* v, int nc, double amount, double* added)
    {
        if (amount <= 0.0005) { on = false; for (int c = 0; c < nc; ++c) added[c] = 0; return; }             // AIR at 0: nothing runs
        if (! on) { on = true; for (int c = 0; c < 2; ++c) { hi[c].reset(); mid[c].reset(); } envH = envM = 0; }       // switched in: its filters start empty
        double h[2] = {}, m[2] = {}, ph = 0, pm = 0;
        for (int c = 0; c < nc; ++c) { h[c] = 2.2 * hi[c].process (v[c]); m[c] = 0.5 * mid[c].process (v[c]); ph = std::max (ph, h[c] * h[c]); pm = std::max (pm, m[c] * m[c]); }
        envH += (1.0 - (ph > envH ? att : rel)) * (ph - envH); envM += (1.0 - (pm > envM ? att : rel)) * (pm - envM);
        {
            const double gH = amount * dbToGain (gainDb (envH, 10.0, -30.0, 0.5)), gM = amount * dbToGain (gainDb (envM, 6.0, -34.0, 0.7));
            for (int c = 0; c < nc; ++c) { added[c] = h[c] * gH + m[c] * gM; v[c] += added[c]; }
        }
    }
};

// A shelving filter whose gain can move every sample (the two lines). At 0 dB its two halves are identical, so
// what goes in comes out untouched; run() is skipped altogether once it has rung out.
struct Shelf
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = {}, z2[2] = {}, cs = 1, al = 0, forDb = 1.0e9; bool low = true;
    void setFreq (double fs, double f, bool isLow) { const double w = 2 * kPi * std::min (f, fs * 0.45) / fs; cs = std::cos (w); al = std::sin (w) * 0.70710678118654752; low = isLow; forDb = 1.0e9; }   // (slope 1: as steep as a shelf gets without a bump)
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; forDb = 1.0e9; }
    inline void setDb (double db)
    {
        if (db == forDb || (db != 0.0 && std::abs (db - forDb) < 0.002)) return;                 // (a line that is level costs nothing; 0 dB is always set exactly)
        forDb = db; const double A = std::exp (db * 0.05756462732485115), q = 2.0 * std::sqrt (A) * al, p = A + 1, m = A - 1; double a0;
        if (low) { b0 = A * (p - m * cs + q); b1 = 2 * A * (m - p * cs); b2 = A * (p - m * cs - q); a0 = p + m * cs + q; a1 = -2 * (m + p * cs); a2 = p + m * cs - q; }
        else     { b0 = A * (p + m * cs + q); b1 = -2 * A * (m + p * cs); b2 = A * (p + m * cs - q); a0 = p - m * cs + q; a1 = 2 * (m - p * cs); a2 = p - m * cs - q; }
        const double k = 1.0 / a0; b0 *= k; b1 *= k; b2 *= k; a1 *= k; a2 *= k;
    }
    inline double run (int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
    inline bool silent() const { return z1[0] == 0 && z1[1] == 0 && z2[0] == 0 && z2[1] == 0; }
    inline void settle() { if (std::abs (z1[0]) + std::abs (z1[1]) + std::abs (z2[0]) + std::abs (z2[1]) < 1.0e-13) z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

// The shaping itself, shared by the engine and by the window's redraw of a kept hit.
struct Shaper
{
    Fatten fat; Air air; double gLo = 0, gHi = 0, aG = 0.5, rate = 48000;      // the two gains (dB), glided over 0.3 ms
    Shelf ls, hs; Biquad punchLp[2]; bool punchWas = false;                    // two lines: the two shelves, and the low band PUNCH is given
    void prepare (double fs) { rate = fs; fat.prepare (fs); air.prepare (fs); aG = 1 - std::exp (-1.0 / (0.0003 * fs)); gLo = gHi = 0; ls.reset(); hs.reset(); for (auto& f : punchLp) f.reset(); punchWas = false; }
    void setFreq (double hz) { ls.setFreq (rate, hz, true); hs.setFreq (rate, hz, false); for (auto& f : punchLp) f.lowpass (rate, hz); }
    // lo, hi: the two bands (nc channels), shaped in place. ms: time since the hit started (large when no hit is sounding).
    // w: 1 if this hit is shaped, 0 if it is left alone. airAdded: what AIR put on top (it is already in hi).
    // The whole sound travels in `lo`, and `hi` is empty on the way in.
    inline void run (double* lo, double* hi, int nc, double ms, double w, const Settings& s, double* airAdded)
    {
        const double tLo = ms > 400.0 ? 0.0 : w * (s.split ? s.low : s.full).at (ms), tHi = (ms > 400.0 || ! s.split) ? 0.0 : w * s.high.at (ms);       // (a line is over 40 ms after its last dot)
        gLo += aG * (tLo - gLo); gHi += aG * (tHi - gHi);
        if (tLo == 0.0 && std::abs (gLo) < 1.0e-5) gLo = 0.0; if (tHi == 0.0 && std::abs (gHi) < 1.0e-5) gHi = 0.0;   // between hits the gain is exactly 1, and costs nothing
        if (s.split)
        {   // two lines: they are the gains of two shelves. At 0 dB a shelf passes the sound untouched and is left out once it has rung out.
            if (gLo != 0.0 || ! ls.silent()) { ls.setDb (gLo); for (int c = 0; c < nc; ++c) lo[c] = ls.run (c, lo[c]); if (gLo == 0.0) ls.settle(); }
            if (gHi != 0.0 || ! hs.silent()) { hs.setDb (gHi); for (int c = 0; c < nc; ++c) lo[c] = hs.run (c, lo[c]); if (gHi == 0.0) hs.settle(); }
            if (s.punch >= 1.0e-4)
            {   // PUNCH works on the low end: it is taken out with a low-pass, fattened, and only what PUNCH changed is put back
                if (! punchWas) { for (auto& f : punchLp) f.reset(); punchWas = true; }
                double band[2] = { punchLp[0].process (lo[0]), nc > 1 ? punchLp[1].process (lo[1]) : 0.0 }, was[2] = { band[0], band[1] };
                fat.process (band, nc, s.punch); for (int c = 0; c < nc; ++c) lo[c] += band[c] - was[c];
            }
            else punchWas = false;
        }
        else
        {
            const double a = gLo != 0.0 ? dbToGain (gLo) : 1.0, b = gHi != 0.0 ? dbToGain (gHi) : 1.0;
            for (int c = 0; c < nc; ++c) { lo[c] *= a; hi[c] *= b; }
            fat.process (lo, nc, s.punch);
        }
        double y[2] = { lo[0] + hi[0], nc > 1 ? lo[1] + hi[1] : 0.0 };
        air.process (y, nc, s.air, airAdded);
        for (int c = 0; c < nc; ++c) hi[c] += airAdded[c];
    }
};

// The window's LOW and HIGH views. The signal itself is never split, so the sound is taken apart for the picture only.
// A low-pass run forwards and then backwards has no phase shift, so the low part and the rest (24 dB/oct each) line up
// with the sound and add back to it exactly.
inline void splitForView (const float* x, int n, double rate, double hz, float* lo, float* hi)
{
    Biquad f; f.lowpass (rate, hz); for (int i = 0; i < n; ++i) lo[i] = (float) f.process (x[i]);
    f.reset(); for (int i = n - 1; i >= 0; --i) lo[i] = (float) f.process (lo[i]);
    for (int i = 0; i < n; ++i) hi[i] = x[i] - lo[i];
}
// A kept hit redrawn: x is the kept hit (mono, the whole sound) at `rate`; it starts `pre` samples in. out gets the
// result, the whole sound again. (For the LOW and HIGH views, take both apart with splitForView.)
inline void renderHit (const float* x, int n, double rate, int pre, const Settings& s, float* out)
{
    Shaper sh; sh.prepare (rate); sh.setFreq (s.splitHz);
    float pk = 1e-5f; for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (x[i])); sh.fat.P = pk;      // (in the track the hits before it set this)
    for (int i = 0; i < n; ++i)
    {
        double l = x[i], h = 0, added = 0;
        sh.run (&l, &h, 1, (double) (i - pre) * 1000.0 / rate, 1.0, s, &added);
        out[i] = (float) (l + h);
    }
}

// A kept hit: 16-bit samples and the level 32767 stands for. (It is only ever drawn, and 48 of them at full width were most of the memory.)
struct HitSlot { std::atomic<uint32_t> seq { 0 }; int len = 0; float peak = 0, scale = 1; std::vector<int16_t> x; };
struct Meters { std::atomic<float> peak { -100 }, in { -100 }; std::atomic<int> hits { 0 }; std::atomic<bool> lastLoud { true }; };

class Engine
{
public:
    Meters meters;
    Engine() { for (auto& s : slots) s.x.assign (kCapLen, 0); }

    void prepare (double sampleRate, int)
    {
        sr = sampleRate; ahead = (int) std::lround (kAheadMs * 0.001 * sr); dec = std::max (1, (int) std::ceil (sr / 48000.0 - 1e-9)); capRate = sr / dec;
        cap = 1; while (cap < ahead + 16) cap <<= 1;
        for (auto& d : dl) d.assign ((size_t) cap, 0.0);
        ringLen = 1; while (ringLen < (int) (capRate * 0.7)) ringLen <<= 1;
        ring.assign ((size_t) ringLen, 0.0f);
        shaper.prepare (sr); lastSplit = -1;
        aFastR = std::exp (-1.0 / (0.005 * sr)); aSlowA = 1 - std::exp (-1.0 / (0.015 * sr)); aSlowR = 1 - std::exp (-1.0 / (0.060 * sr));
        reset();
    }
    void reset()
    {
        for (auto& d : dl) std::fill (d.begin(), d.end(), 0.0); std::fill (ring.begin(), ring.end(), 0.0f);
        msDry = msWet = 0; seen = 0; matchG = 1; for (int c = 0; c < 2; ++c) { clipX[c] = 0; clipF[c] = 0; }
        wp = 0; rp = 0; decN = 0; fast = slow = 0; since = 1 << 30; pos = 1 << 30; w = 1; hitPk = 0; loudRef = 0; capPending = false; pkOut = pkIn = 0;
        trigXo.reset(); for (auto& f : soloXo) f.reset(); shaper.prepare (sr); lastSplit = -1;
    }
    void forget() { clearAsked.store (true); }                                  // RELEARN: drop the kept hits (asked from the window)
    int latency() const { return eff; }
    double captureRate() const { return capRate; }
    int preSamples() const { return (int) std::lround (kPreMs * 0.001 * capRate); }
    // one of the kept hits (0 = the oldest still kept); false if it was being rewritten
    bool readHit (int index, std::vector<float>& x, float& peak) const
    {
        const int total = meters.hits.load(), kept = std::min (total, (int) kSlots); if (index < 0 || index >= kept) return false;
        const auto& s = slots[(size_t) ((total - kept + index) % kSlots)];
        for (int tries = 0; tries < 4; ++tries)
        {
            const uint32_t a = s.seq.load (std::memory_order_acquire); if (a & 1u) continue;
            const int n = std::clamp (s.len, 0, (int) kCapLen); const float k = s.scale; x.resize ((size_t) n);
            for (int i = 0; i < n; ++i) x[(size_t) i] = k * (float) s.x[(size_t) i]; peak = s.peak;
            if (s.seq.load (std::memory_order_acquire) == a) return n > 0;
        }
        return false;
    }

    // scL, scR: the sidechain input, if there is one (used when the hits are found there)
    void process (float* L, float* R, int n, const Settings& s, const float* scL = nullptr, const float* scR = nullptr)
    {
        eff = s.ahead ? ahead : 0; double sumDry = 0, sumWet = 0;
        if (clearAsked.exchange (false)) meters.hits.store (0);
        if (s.splitHz != lastSplit) { trigXo.set (sr, s.splitHz); for (auto& f : soloXo) f.set (sr, s.splitHz); shaper.setFreq (s.splitHz); lastSplit = s.splitHz; }
        const int kind = s.split ? 1 : 0;
        if (kind != wasKind) { shaper.ls.reset(); shaper.hs.reset(); }                  // one line or two: the other's filters start empty
        const bool bandSolo = kind == 1 && (s.solo == soloLow || s.solo == soloHigh); if (bandSolo && ! soloWas) for (auto& f : soloXo) f.reset(); soloWas = bandSolo;
        wasKind = kind; const int trig = (! s.split && (s.trigger == trigLow || s.trigger == trigHigh)) ? (int) trigFull : s.trigger;
        if (trig != wasTrig) { trigXo.reset(); wasTrig = trig; }                        // (the filters that find hits in one band start empty too)
        const double thr = dbToGain (12.0 - 8.0 * std::clamp (s.sense, 0.0, 1.0)), outG = dbToGain (s.outDb), ceil_ = dbToGain (std::min (0.0, s.ceilingDb));
        const int span = (int) (kSpanMs * 0.001 * sr), refr = (int) (0.040 * sr), hitWin = (int) (0.040 * sr), hitFade = (int) (0.020 * sr);
        const double msPer = 1000.0 / sr, loudFall = std::exp (-1.0 / (4.0 * sr));
        for (int i = 0; i < n; ++i)
        {
            const double x[2] = { L[i], R[i] };
            // find the hits: a fast follower breaking away from a slow one
            double a = std::max (std::abs (x[0]), std::abs (x[1]));
            if (kind == 1 && (trig == trigLow || trig == trigHigh)) { double l, h; trigXo.split (0.5 * (x[0] + x[1]), l, h); a = std::abs (trig == trigLow ? l : h); }   // (there are no bands in the signal: a steep pair of filters, for finding hits only)
            else if (trig == trigExt) a = scL != nullptr ? std::max (std::abs ((double) scL[i]), std::abs ((double) (scR ? scR : scL)[i])) : 0.0;
            fast = a > fast ? a : fast * aFastR; slow += (a > slow ? aSlowA : aSlowR) * (a - slow);
            if (since < (1 << 30)) ++since;
            loudRef *= loudFall;
            if (fast > thr * std::max (slow, 1.0e-4) && fast > 0.003 && since > refr)
            {
                if (pos < span && pos > (int) (0.05 * sr) && capPending) keep (pos);          // the hit before it ends here
                since = 0; pos = -eff; hitPk = 0; capPending = true; w = s.hits == hitsAll ? 1.0 : w;
            }
            if (pos < 0) hitPk = std::max (hitPk, a);
            if (pos == 0)
            {   // the hit arrives: loud or quiet, against the loudest of the last seconds
                hitPk = std::max (hitPk, a); const bool loud = hitPk >= loudRef * 0.4; loudRef = std::max (loudRef, hitPk); meters.lastLoud.store (loud);
                w = s.hits == hitsAll ? 1.0 : (s.hits == hitsLoud) == loud ? 1.0 : 0.0; slotPeak = (float) hitPk;
            }
            // the sound, 2 ms late, so the line is in place when the hit comes (it is never split)
            double dlo[2], dhi[2] = { 0.0, 0.0 };                                                          // (dhi: what AIR adds ends up here)
            for (int c = 0; c < 2; ++c) { dl[c][(size_t) wp] = x[c]; dlo[c] = dl[c][(size_t) ((wp - eff) & (cap - 1))]; }
            wp = (wp + 1) & (cap - 1);
            if (++decN >= dec) { decN = 0; ring[(size_t) rp] = (float) (0.5 * (dlo[0] + dlo[1])); rp = (rp + 1) & (ringLen - 1); }
            const double dry[2] = { dlo[0], dlo[1] };

            double airAdded[2]; const double ms = pos < (1 << 29) ? (double) pos * msPer : 1.0e9;
            shaper.run (dlo, dhi, 2, ms, w, s, airAdded);
            double hitGate = 0; if (pos < hitWin) hitGate = 1; else if (pos < hitWin + hitFade) hitGate = 1.0 - (double) (pos - hitWin) / hitFade;
            for (int c = 0; c < 2; ++c)
            {
                double wet = dlo[c] + dhi[c], y;
                if (bandSolo) { double l, h; soloXo[c].split (wet, l, h); y = s.solo == soloLow ? l : h; }                    // (the result through a steep pair of filters, for listening only)
                else if (s.solo == soloHits) y = wet * hitGate; else if (s.solo == soloTails) y = wet * (1 - hitGate);
                else if (s.delta) y = wet - dry[c];
                else { y = dry[c] + s.mix * (wet - dry[c]); sumDry += dry[c] * dry[c]; sumWet += y * y; if (s.match) y *= matchG; }
                y *= outG;
                if (s.clip != clipOff)
                {   // the ceiling, drawn without aliasing: the average of the clipping curve between this sample and the last
                    const bool hard = s.clip == clipHard; const double F = clipArea (y, ceil_, hard), dx = y - clipX[c];
                    const double out = std::abs (dx) > 1.0e-6 ? (F - clipF[c]) / dx : clipCurve (0.5 * (y + clipX[c]), ceil_, hard);
                    clipX[c] = y; clipF[c] = F; y = std::clamp (out, -ceil_, ceil_);
                }
                (c ? R : L)[i] = (float) y; pkOut = std::max (pkOut, std::abs (y));
            }
            pkIn = std::max (pkIn, a);
            if (pos < (1 << 29)) { ++pos; if (pos == span && capPending) keep (span); if (pos > span + (int) (0.1 * sr)) pos = 1 << 30; }
        }
        {   // LEVEL MATCH: as loud out as in, over the last seconds (silence is skipped, so it holds through gaps)
            const double bDry = sumDry / (2.0 * n), bWet = sumWet / (2.0 * n);
            if (bDry > 1.0e-7) { const double secs = (double) n / sr; seen += secs; const double k = seen < 6.0 ? secs / seen : 1 - std::exp (-secs / 6.0); msDry += k * (bDry - msDry); msWet += k * (bWet - msWet); }
            const double want = (s.match && msWet > 1.0e-12) ? std::clamp (std::sqrt (msDry / msWet), 0.25, 4.0) : 1.0; matchG += (1 - std::exp (-(double) n / (0.3 * sr))) * (want - matchG);
        }
        const double fall = std::exp (-(double) n / (1.0 * sr));
        auto hold = [fall] (std::atomic<float>& m, double v) { const double db = gainToDb (v), was = m.load (std::memory_order_relaxed); m.store ((float) std::max (db, was - (1 - fall) * 40.0), std::memory_order_relaxed); };
        hold (meters.peak, pkOut); hold (meters.in, pkIn); pkOut = pkIn = 0;
    }

private:
    static inline double clipCurve (double x, double c, bool hard)
    {
        const double m = std::abs (x); if (hard) return std::clamp (x, -c, c);
        const double t = 0.5 * c; return m <= t ? x : std::copysign (t + (c - t) * std::tanh ((m - t) / (c - t)), x);
    }
    static inline double clipArea (double x, double c, bool hard)       // the area under the clipping curve from 0 to x
    {
        const double m = std::abs (x);
        if (hard) return m <= c ? 0.5 * m * m : c * m - 0.5 * c * c;
        const double t = 0.5 * c, w = c - t; if (m <= t) return 0.5 * m * m;
        const double u = (m - t) / w; return 0.5 * t * t + t * (m - t) + w * w * (u + std::log1p (std::exp (-2.0 * u)) - 0.6931471805599453);
    }
    // copy the hit that started `len` samples ago (plus 10 ms before it) out of the ring into the next slot
    void keep (int len)
    {
        capPending = false;
        const int pre = preSamples(), n = std::min ((int) kCapLen, len / dec + pre), total = meters.hits.load();
        auto& s = slots[(size_t) (total % kSlots)];
        s.seq.fetch_add (1, std::memory_order_release);
        const int start = rp - n;
        float top = 1.0e-9f; for (int i = 0; i < n; ++i) top = std::max (top, std::abs (ring[(size_t) ((start + i) & (ringLen - 1))]));
        const float k = 32767.0f / top;
        for (int i = 0; i < n; ++i) s.x[(size_t) i] = (int16_t) std::lrint (k * ring[(size_t) ((start + i) & (ringLen - 1))]);
        s.len = n; s.peak = slotPeak; s.scale = top / 32767.0f;
        s.seq.fetch_add (1, std::memory_order_release); meters.hits.store (total + 1);
    }
    double sr = 48000, capRate = 48000; int ahead = 96, eff = 96, dec = 1;
    double msDry = 0, msWet = 0, seen = 0, matchG = 1, clipX[2] = {}, clipF[2] = {};
    LR4 trigXo, soloXo[2]; bool soloWas = false; double lastSplit = -1; int wasKind = -1, wasTrig = -1; Shaper shaper;
    std::vector<double> dl[2]; int cap = 1, wp = 0;
    std::vector<float> ring; int ringLen = 1, rp = 0, decN = 0;
    double fast = 0, slow = 0, aFastR = 0.99, aSlowA = 0.01, aSlowR = 0.001, hitPk = 0, loudRef = 0, w = 1, pkOut = 0, pkIn = 0; float slotPeak = 0;
    int since = 1 << 30, pos = 1 << 30; bool capPending = false; std::atomic<bool> clearAsked { false };
    HitSlot slots[kSlots];
};
} // namespace tw
