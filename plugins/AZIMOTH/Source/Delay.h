#pragma once
// THE DELAY, on the track's way out (after OUTPUT, on the front left / right): NORMAL (left and right each repeat on their
// own) or PING-PONG (the track, summed, bounces left, right, left...). Every repeat goes through a band-pass (FREQ, Q) and,
// for dub, a tape-like DRIVE. Times in ms or as notes at the song's tempo, up to 2 s. MIX: the dry stays full to 50 %, the
// echoes reach full at 50 %. DUCK: the echoes dip while the track (or the sidechain, as DUCK KEY says) plays, and swell back
// in the gaps (up to 30 dB, back over RELEASE).
#include "Engine.h"

namespace az
{
inline juce::StringArray delayNoteNames() { return { "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2T", "1/2", "1/2D", "1/1" }; }
inline double delayNoteBeats (int i)
{
    static const double b[] = { 1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2, 3.0 / 4, 2.0 / 3, 1.0, 1.5, 4.0 / 3, 2.0, 3.0, 4.0 };
    return b[std::max (0, std::min (15, i))];
}

struct DelaySettings
{
    bool on = false; int mode = 0;               // 0 NORMAL, 1 PING-PONG
    double tL = 0.3, tR = 0.3;                   // seconds
    double fb = 0.35, freq = 2000, q = 0.5, drive = 0, mix = 0.25;
    double duck = 0, duckRel = 0.3;              // DUCK 0..1, its release in seconds
};

struct DelayFx
{
    void prepare (double rate)
    {
        sr = rate; cap = (int) (sr * 2.1) + 8;
        for (auto* b : { &bl, &br }) b->assign ((size_t) cap, 0.0f);
        w = 0; sL = sR = -1; fL.rate = fR.rate = rate; reset();
    }
    void reset() { for (auto* b : { &bl, &br }) std::fill (b->begin(), b->end(), 0.0f); for (auto* f : { &fL, &fR }) f->z1 = f->z2 = 0; designed = -1; env = 0; duckG = 1; }
    double duckDb() const { return 20.0 * std::log10 (std::max (1e-6, duckG)); }   // the echoes' dip now (0: none)
    // l / r: the track's front left and right, in place
    void process (float* l, float* r, int n, const DelaySettings& d, const float* duckKey = nullptr)
    {
        if (cap <= 0) return;
        if (! d.on) { if (wasOn) { reset(); wasOn = false; } return; }
        wasOn = true;
        const double key = d.freq * 1000.0 + d.q;
        if (key != designed) { fL.bp (d.freq, d.q); fR.bp (d.freq, d.q); designed = key; }
        const double tgtL = std::max (1.0, std::min ((double) cap - 4, d.tL * sr)), tgtR = std::max (1.0, std::min ((double) cap - 4, d.tR * sr));
        if (sL < 0) { sL = tgtL; sR = tgtR; }
        const double glide = 1.0 - std::exp (-1.0 / (0.05 * sr));          // a new time glides in over ~50 ms (no zipper, a little pitch bend)
        const double k = 1.0 + 4.0 * d.drive, fb = std::min (0.98, d.fb);
        const float dryG = (float) std::min (1.0, 2.0 * (1.0 - d.mix)), wetG = (float) std::min (1.0, 2.0 * d.mix);
        // the key's level follows it closely (3 ms up, 40 ms down); the dip comes in fast (4 ms) and lets go over RELEASE
        const double att = 1.0 - std::exp (-1.0 / (0.003 * sr)), rel = 1.0 - std::exp (-1.0 / (0.04 * sr));
        const double gDown = 1.0 - std::exp (-1.0 / (0.004 * sr)), gUp = 1.0 - std::exp (-1.0 / (std::max (0.02, d.duckRel) / 3.0 * sr));
        for (int s = 0; s < n; ++s)
        {
            double dg = 1.0;
            if (d.duck > 0.001 && duckKey != nullptr)
            {   // the key's level (fast up, RELEASE down): -45 dB and below leaves the echoes alone, -15 dB and up dips them fully
                const double a = std::abs ((double) duckKey[s]);
                env += (a - env) * (a > env ? att : rel);
                const double lev = 20.0 * std::log10 (env + 1e-9), k = std::max (0.0, std::min (1.0, (lev + 45.0) / 30.0));
                dg = std::pow (10.0, -30.0 * d.duck * k / 20.0);
            }
            duckG += (dg - duckG) * (dg < duckG ? gDown : gUp);       // (RELEASE: back to within 1 dB or so)
            sL += (tgtL - sL) * glide; sR += (tgtR - sR) * glide;
            const double eL = read (bl, sL), eR = read (br, sR);               // the echoes now
            auto shape = [&] (BP& f, double x) { x = f.run (x); return d.drive > 0.001 ? std::tanh (k * x) / k * (1.0 + 0.3 * d.drive) : x; };
            double inL, inR;
            // what goes into a line is filtered (and driven) on the way in: every repeat, the first too, has the delay's tone,
            // and each further round darkens it again
            if (d.mode == 1)
            {   // PING-PONG: the track into the left line; the left's echo feeds the right, the right's the left
                inL = shape (fL, 0.5 * (l[s] + r[s]) + fb * eR);
                inR = eL;
            }
            else { inL = shape (fL, l[s] + fb * eL); inR = shape (fR, r[s] + fb * eR); }
            bl[(size_t) w] = (float) inL; br[(size_t) w] = (float) inR; w = (w + 1) % cap;
            // what comes out is filtered like what goes round (so the first repeat matches the rest)
            const float wg = wetG * (float) duckG;
            l[s] = dryG * l[s] + wg * (float) eL;
            r[s] = dryG * r[s] + wg * (float) eR;
        }
    }

private:
    struct BP
    {   // band-pass, 0 dB at its centre (RBJ)
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0, rate = 48000;
        void bp (double f, double q)
        {
            f = std::max (40.0, std::min (0.45 * rate, f)); q = std::max (0.1, q);
            const double w0 = 2 * 3.14159265358979 * f / rate, al = std::sin (w0) / (2 * q), a0 = 1 + al;
            b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * std::cos (w0) / a0; a2 = (1 - al) / a0;
        }
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    double read (const std::vector<float>& b, double d) const
    {   // d samples ago (fractional, linear)
        const double p = w - d; const int i = (int) std::floor (p); const double f = p - i;
        const float a = b[(size_t) ((i % cap + cap) % cap)], c = b[(size_t) (((i + 1) % cap + cap) % cap)];
        return a + (c - a) * f;
    }
    double sr = 48000; int cap = 0, w = 0; double sL = -1, sR = -1, designed = -1, env = 0, duckG = 1; bool wasOn = false;
    std::vector<float> bl, br; BP fL, fR;
};

// ---- the delay's own presets (as in a synth's FX rack): normal, ping-pong and dub
struct DelayPreset
{
    const char* name; int mode; bool sync; int noteL, noteR; float msL, msR; float fb, freq, q, drive, mix; float duck = 0;
};
inline const std::vector<DelayPreset>& delayPresets()
{
    // name, mode (0 NORMAL, 1 PING-PONG), sync, note L / R (delayNoteNames), ms L / R (when not synced), feedback %, freq Hz, Q, drive %, mix %, duck %
    static const std::vector<DelayPreset> p {
        { "Normal \xc2\xb7 1/4 Vocal",                 0, true,  10, 10, 0, 0,     28, 2200, 0.45f, 0,  20, 45 },
        { "Normal \xc2\xb7 Ducked Vocal 1/8D",       0, true,   8,  8, 0, 0,     42, 2400, 0.40f, 0,  28, 70 },
        { "Normal \xc2\xb7 Dotted 8th",                0, true,   8,  8, 0, 0,     35, 2500, 0.40f, 0,  22, 30 },
        { "Normal \xc2\xb7 310 ms, 9 Repeats",         0, false,  0,  0, 310, 310, 62, 3000, 0.35f, 0,  24, 25 },
        { "Normal \xc2\xb7 380 ms Feedback Gallop",    0, false,  0,  0, 380, 380, 70, 1800, 0.55f, 10, 22 },
        { "Normal \xc2\xb7 Slap 110 ms",               0, false,  0,  0, 110, 110,  8, 3500, 0.30f, 0,  25 },
        { "Normal \xc2\xb7 Slap Unlinked",             0, false,  0,  0,  96, 128, 10, 3500, 0.30f, 0,  25 },
        { "Normal \xc2\xb7 Stereo Width (Haas)",       0, false,  0,  0,   7,  19,  0, 6000, 0.20f, 0,  30 },
        { "Normal \xc2\xb7 1/8 Doubler",               0, true,   7,  7, 0, 0,     12, 4000, 0.25f, 0,  18 },
        { "Ping-Pong \xc2\xb7 1/8",                    1, true,   7,  7, 0, 0,     40, 2500, 0.40f, 0,  24 },
        { "Ping-Pong \xc2\xb7 Dotted 8th Groove",      1, true,   8,  8, 0, 0,     45, 2200, 0.45f, 0,  22, 30 },
        { "Ping-Pong \xc2\xb7 1/4 Wide Throw",         1, true,  10, 10, 0, 0,     50, 2000, 0.50f, 0,  28, 40 },
        { "Ping-Pong \xc2\xb7 Classic 231 ms",         1, false,  0,  0, 231, 231, 48, 2800, 0.35f, 0,  25 },
        { "Ping-Pong \xc2\xb7 Slap Band-Pass",         1, false,  0,  0, 120, 120, 20, 1400, 1.20f, 0,  26 },
        { "Ping-Pong \xc2\xb7 1/16 Stutter",           1, true,   4,  4, 0, 0,     55, 3000, 0.60f, 0,  20 },
        { "Dub \xc2\xb7 Roots Echo",                   0, true,  11, 11, 0, 0,     68,  900, 0.80f, 35, 30 },
        { "Dub \xc2\xb7 Tape Spiral",                  0, true,   8,  8, 0, 0,     88, 1100, 0.90f, 60, 30 },
        { "Dub \xc2\xb7 Snare Throw",                  1, true,  10, 10, 0, 0,     72, 1500, 1.40f, 40, 35 },
        { "Dub \xc2\xb7 Space Echo 3/16",              0, true,   5,  5, 0, 0,     75,  800, 0.70f, 50, 28 },
        { "Dub \xc2\xb7 Melodica Bounce",              1, true,   8,  7, 0, 0,     70, 1300, 1.00f, 30, 30 },
        { "Dub \xc2\xb7 Endless Siren",                1, true,  10, 11, 0, 0,     95,  700, 1.60f, 70, 32 },
    };
    return p;
}
inline juce::String delayPresetName (const DelayPreset& d) { return juce::String (juce::CharPointer_UTF8 (d.name)); }
} // namespace az
