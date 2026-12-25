#pragma once
// AZIMOTH engine. A source (this track) placed in a room around a listener, or (CLASSIC) the track's left and right as two sources:
//   direct sound : distance (delay, level, air), the ears' time difference (Woodworth), head shadow (Brown-Duda) plus a
//                  broadband level difference, duller behind, the ear's notch moving with height
//   reflections  : image sources of a shoebox room up to order 3, each from its own direction; every surface has a
//                  material (absorption in three bands, roughness: the rough part of each bounce is diffused)
//   tail         : 16-line feedback delay network, three-band decay worked out from the materials (Eyring), or a PLATE,
//                  a SPRING, a GATED or a BLOOM tail, or VINTAGE (an era's bandwidth, bits, converter and wobble)
// Everything that depends on the room lives in a Core, built off the audio thread; a new room crossfades in (30 ms).
#include "Modes.h"
#include <juce_dsp/juce_dsp.h>
#include "Shapes.h"
#include "TreeWidth.h"
#include <map>
#include <mutex>
#include <array>
#include <complex>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include <limits>

namespace az
{
static constexpr double PI = 3.14159265358979323846, C = 343.0, HEAD = 0.0875;

enum Mode { Room = 0, Chamber, Hall, PlateM, SpringM, Gated, BloomM, Vintage, SwellM, ReverseM, IRM, kModes };
inline const char* modeName (int m) { static const char* n[] = { "ROOM", "CHAMBER", "HALL", "PLATE", "SPRING", "GATED", "BLOOM", "VINTAGE", "SWELL", "REVERSE", "IR" }; return n[m]; }
// SWELL, REVERSE and IR: the room's sound comes from a convolution (the room's own response reshaped, or an imported impulse
// response); the core then only places the direct sound
inline bool convMode (int m) { return m == SwellM || m == ReverseM || m == IRM; }
// no room drawn, no reflections worked out: PLATE, SPRING and IR (SWELL and REVERSE take their colour from the room)
inline bool roomless (int m) { return m == PlateM || m == SpringM || m == IRM; }

// wall materials: absorption at low (~125-250 Hz), mid (~500 Hz-1 kHz), high (~2-4 kHz), and roughness (scattering).
// Rounded from standard acoustics tables.
struct Material { const char* name; double lo, mid, hi, scat; };
inline const Material* materials()
{
    static const Material m[] = {
        { "BRICK",    0.03, 0.03, 0.05, 0.45 }, { "CONCRETE", 0.01, 0.02, 0.03, 0.10 }, { "TILE",     0.01, 0.01, 0.02, 0.05 },
        { "GLASS",    0.30, 0.15, 0.05, 0.05 }, { "DRYWALL",  0.22, 0.06, 0.08, 0.10 }, { "WOOD",     0.25, 0.12, 0.09, 0.15 },
        { "PLASTER",  0.02, 0.04, 0.05, 0.12 }, { "CARPET",   0.05, 0.30, 0.60, 0.20 }, { "CURTAINS", 0.10, 0.45, 0.65, 0.35 },
        { "PANELS",   0.30, 0.85, 0.90, 0.40 }, { "STONE",    0.02, 0.03, 0.04, 0.60 } };
    return m;
}
constexpr int kMaterials = 11;
enum Mat { Brick = 0, Concrete, Tile, Glass, Drywall, Wood, Plaster, Carpet, Curtains, Panels, Stone };

// the room: shared by every linked track
struct RoomSettings
{
    int mode = Hall;
    double size = 1.0;          // x the mode's dimensions (0.5..2)
    double decay = 0;           // s; 0 = from the materials
    double predelayMs = 0;
    int walls = -1, floor = -1, ceiling = -1;                   // material index, -1 = the mode's
    std::array<int, 4> wall { -1, -1, -1, -1 };                 // left, right, back, front: -1 = as the walls
    int era = 84; double twang = 0.35;
    double width = 1.0;
    double diffusion = 0.5;     // how rough the walls act: 0 = mirror-smooth, 0.5 = as the materials are, 1 = twice as rough
    int shape = 0;              // the floor plan (Shapes.h)
    Outline custom;             // the drawn one (CUSTOM)
    // the listener (the mic): where in the room (fractions of its width, and of its length from the back) and which way it faces
    // (degrees, + to the right). The tracks stay where they are: their places are measured from the stage's centre, 0.5 / 0.42
    double lisX = 0.5, lisY = 0.42, lisTurn = 0;
    bool operator== (const RoomSettings& o) const
    {
        return mode == o.mode && shape == o.shape && (shape != Custom || custom == o.custom) && size == o.size && decay == o.decay && predelayMs == o.predelayMs && walls == o.walls && floor == o.floor
            && ceiling == o.ceiling && wall == o.wall && era == o.era && twang == o.twang && width == o.width && diffusion == o.diffusion
            && lisX == o.lisX && lisY == o.lisY && lisTurn == o.lisTurn;
    }
    bool operator!= (const RoomSettings& o) const { return ! (*this == o); }
};

// The EQs are made of bands, as many as the pools hold: each on or off, a low shelf, a bell or a high shelf.
// DECAY EQ: how long each part of the spectrum rings, as a multiplier of the room's own decay (from its materials), x0.25 .. x4.
// POST (REVERB) EQ: the reverb's sound (reflections + tail), in dB, between a low cut and a high cut (12 dB/oct).
// BRIGHTNESS tilts both: a brighter reverb rings longer up top and sounds brighter (-1 .. +1).
struct EqBand
{
    bool on = false; int type = 1; float f = 1000, v = 1, q = 0.7f;           // type: 0 low shelf, 1 bell, 2 high shelf
    bool operator== (const EqBand& o) const { return on == o.on && type == o.type && f == o.f && v == o.v && q == o.q; }
};
constexpr int kDecayBands = 6, kPostBands = 8;
struct DecayEq
{
    std::array<EqBand, kDecayBands> b {}; float bright = 0;
    bool operator== (const DecayEq& o) const { return b == o.b && bright == o.bright; }
};
struct PostEq
{
    float lowCut = 120, highCut = 20000, bright = 0; std::array<EqBand, kPostBands> b {};
    bool operator== (const PostEq& o) const { return lowCut == o.lowCut && highCut == o.highCut && bright == o.bright && b == o.b; }
};
// the ECHOGRAM's data: this track's direct sound and each reflection as the room model has them now (arrival in ms, level,
// the surface for a first bounce). The audio thread writes it every 512 samples; the display reads it (a torn frame only blurs)
struct EchoSnap
{
    static constexpr int N = 160;
    std::atomic<int> n { 0 }, version { 0 };
    std::atomic<float> dirMs { 0 }, dirG { 0 };
    std::array<std::atomic<float>, N> ms {}, g {};
    std::array<std::atomic<int>, N> side {}, mat {}, order {};     // side 0 left 1 right 2 back 3 front 4 floor 5 ceiling, -1 several; mat: its material
};
constexpr int kCurve = 96;                                   // points of the decay-time curve the display draws (20 Hz .. 20 kHz)
inline double curveFreq (int i) { return 20.0 * std::pow (1000.0, i / (double) (kCurve - 1)); }

// small filters
struct OnePoleLP { double a = 0, y = 0; void set (double fc, double sr) { a = std::exp (-2 * PI * fc / sr); } double run (double x) { return y = x + a * (y - x); } };
struct OnePoleHP { OnePoleLP l; void set (double fc, double sr) { l.set (fc, sr); } double run (double x) { return x - l.run (x); } };
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void peak (double f, double q, double db, double sr)
    {
        const double A = std::pow (10, db / 40), w = 2 * PI * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
    }
    void shelfHi (double f, double db, double sr)
    {
        const double A = std::pow (10, db / 40), w = 2 * PI * f / sr, c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        const double a0 = (A + 1) - (A - 1) * c + sq;
        b0 = A * ((A + 1) + (A - 1) * c + sq) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0; b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
        a1 = 2 * ((A - 1) - (A + 1) * c) / a0; a2 = ((A + 1) - (A - 1) * c - sq) / a0;
    }
    void shelfLo (double f, double db, double sr)
    {
        const double A = std::pow (10, db / 40), w = 2 * PI * f / sr, c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        const double a0 = (A + 1) + (A - 1) * c + sq;
        b0 = A * ((A + 1) - (A - 1) * c + sq) / a0; b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0; b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
        a1 = -2 * ((A - 1) + (A + 1) * c) / a0; a2 = ((A + 1) + (A - 1) * c - sq) / a0;
    }
    void hp (double f, double q, double sr)
    {
        const double w = 2 * PI * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void flat() { b0 = 1; b1 = b2 = a1 = a2 = 0; }
    bool isFlat() const { return b0 == 1 && b1 == 0 && b2 == 0 && a1 == 0 && a2 == 0; }
    double magDb (double f, double sr) const
    {
        const double w = 2 * PI * f / sr, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
        return 10 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-30);
    }
    void lp (double f, double q, double sr)
    {
        const double w = 2 * PI * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
// head shadow on one ear (Brown & Duda 1998), plus a broadband share; theta: the angle between the ear's axis and the source
struct Shadow
{
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0, g = 1;
    void set (double thetaEarDeg, double sr)
    {
        const double cth = std::cos (thetaEarDeg * PI / 180.0);
        g = std::pow (10.0, (cth >= 0 ? 2.0 * cth : 6.0 * cth) / 20.0);
        const double th = thetaEarDeg * PI / 180.0;
        const double alpha = 1.05 + 0.70 * std::cos (th * 180.0 / 150.0);
        const double w0 = C / HEAD, k = 2.0 * sr, a0 = k + 2 * w0;
        b0 = (alpha * k + 2 * w0) / a0; b1 = (-alpha * k + 2 * w0) / a0; a1 = (-k + 2 * w0) / a0;
    }
    double run (double x) { const double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y * g; }
};
inline void earAngles (double az, double el, double& thL, double& thR)
{
    const double x = std::sin (az * PI / 180) * std::cos (el * PI / 180);
    thR = std::acos (std::max (-1.0, std::min (1.0, x))) * 180 / PI;
    thL = std::acos (std::max (-1.0, std::min (1.0, -x))) * 180 / PI;
}
inline double itdSeconds (double az, double el)
{
    const double x = std::sin (az * PI / 180) * std::cos (el * PI / 180);
    const double lat = std::asin (std::max (-1.0, std::min (1.0, x)));
    return HEAD / C * (lat + std::sin (lat));
}

// a delay line with a fixed size (allocated when built), read with linear interpolation
struct Line
{
    std::vector<float> b; int w = 0, mask = 0;
    void init (int len) { int n = 1; while (n < len + 8) n <<= 1; b.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void push (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
    float tap (double d) const
    {
        d = std::max (1.0, std::min (d, (double) mask - 2));
        const int i = (int) d; const double f = d - i;
        const float a = b[(size_t) ((w - 1 - i) & mask)], c = b[(size_t) ((w - 2 - i) & mask)];
        return (float) (a + (c - a) * f);
    }
    // 4-point Hermite: near-flat to the top of the spectrum, so a wobbling read doesn't dull the tail on its own
    float tap4 (double d) const
    {
        d = std::max (2.0, std::min (d, (double) mask - 3));
        const int i = (int) d; const float f = (float) (d - i);
        const float xm = b[(size_t) ((w - i) & mask)], x0 = b[(size_t) ((w - 1 - i) & mask)], x1 = b[(size_t) ((w - 2 - i) & mask)], x2 = b[(size_t) ((w - 3 - i) & mask)];
        const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

// the source split in three bands, stored side by side: one read gives all three (the reflections' hot loop)
struct Line3
{
    std::vector<float> b; int w = 0, mask = 0;
    void init (int len) { int n = 1; while (n < len + 8) n <<= 1; b.assign ((size_t) n * 4, 0.0f); mask = n - 1; w = 0; }
    void push (float lo, float mid, float hi) { float* p = &b[(size_t) w * 4]; p[0] = lo; p[1] = mid; p[2] = hi; w = (w + 1) & mask; }
    // d already clamped to [1, size - 2]
    // the three bands at delay d, each times its gain (g[3] = 0): four floats side by side, so it runs as one vector op
    float tap (double d, const float* g) const
    {
        const int i = (int) d; const float f = (float) (d - i);
        const float* a = &b[(size_t) ((w - 1 - i) & mask) * 4];
        const float* c = &b[(size_t) ((w - 2 - i) & mask) * 4];
        float v[4];
        for (int k = 0; k < 4; ++k) v[k] = g[k] * (a[k] + (c[k] - a[k]) * f);
        return (v[0] + v[2]) + (v[1] + v[3]);
    }
    // a still reflection over a segment of n samples whose input is already in: sample j is read at delay dLast + (n - 1 - j),
    // i.e. the reads walk forward one row a sample with the same fraction. The fraction and the band gains (times a) are
    // folded once; out1[j] += y * k1, out2[j] += y * k2
    void run (double dLast, const float* g, float a, int n, double* out1, double k1, double* out2, double k2) const
    {
        const int i = (int) dLast; const float f = (float) (dLast - i);
        float ga[4], gc[4];
        for (int k = 0; k < 4; ++k) { ga[k] = g[k] * a * (1.0f - f); gc[k] = g[k] * a * f; }
        int ra = (w - 1 - i - (n - 1)) & mask;
        for (int j = 0; j < n; ++j)
        {
            const float* A = &b[(size_t) ra * 4]; const float* C = &b[(size_t) ((ra - 1) & mask) * 4];
            float v[4];
            for (int k = 0; k < 4; ++k) v[k] = ga[k] * A[k] + gc[k] * C[k];
            const double y = (v[0] + v[2]) + (v[1] + v[3]);
            out1[j] += y * k1; out2[j] += y * k2;
            ra = (ra + 1) & mask;
        }
    }
};

struct Position { double az = 0, el = 0, dist = 2.0; };

// ------------------------------------------------------------------------------------------------------------------------
// How the sound leaves: the output's speakers, and how this track is heard.
//   PLACE + HEADPHONES (stereo out): the direct sound and every reflection reach each ear with its own delay and head shadow
//   PLACE + SPEAKERS, or any surround layout: one delay per path, panned over the speakers by its direction (no ear cues,
//                  so nothing is coloured on monitors)
//   CLASSIC: no direct sound (the dry track passes outside); the track's left and right are two sources in front, at
//                  +-30 degrees, panned over the speakers; the reverb is true stereo
constexpr int kMaxCh = 16;
struct RenderCfg
{
    int nOut = 2;
    std::array<float, kMaxCh> az {}, el {};           // each output channel's speaker direction (degrees)
    std::array<bool, kMaxCh> lfe {};
    bool binaural = true, classic = false, eco = false;    // ECO: reflections up to the 2nd order (a shaped room: its best 44)
    int mic = -1; float micSpace = 2.0f, micHeight = 2.0f;  // MICS (stereo out, PLACE): the setup (MicSetup), the pair's spacing and its height, metres
    int micType = 0;                                        //   and the mics' type (MicType: IDEAL, or an estimate of a classic model)
    bool micOut = false, micAmb = false;                    //   OUTRIGGERS / AMBIENT in use (their faders are live; switching one on or off rebuilds)
    static RenderCfg stereo() { RenderCfg c; c.az[0] = -30; c.az[1] = 30; return c; }
    bool operator== (const RenderCfg& o) const { return nOut == o.nOut && az == o.az && el == o.el && lfe == o.lfe && binaural == o.binaural && classic == o.classic && eco == o.eco
                                                        && mic == o.mic && micSpace == o.micSpace && micHeight == o.micHeight && micType == o.micType && micOut == o.micOut && micAmb == o.micAmb; }
    bool operator!= (const RenderCfg& o) const { return ! (*this == o); }
};

// gains for a sound from (az, el) over the speakers: each speaker by how close it points to the sound ((1 + cos) / 2)^8,
// power-normalised. Two speakers at +-30: hard left at -90, centre in front and behind. Never all zero.
inline void panGains (const RenderCfg& c, double az, double el, double* g)
{
    const double a = az * PI / 180, e = el * PI / 180, v[3] = { std::sin (a) * std::cos (e), std::cos (a) * std::cos (e), std::sin (e) };
    double tot = 0;
    for (int ch = 0; ch < c.nOut; ++ch)
    {
        if (c.lfe[(size_t) ch]) { g[ch] = 0; continue; }
        const double sa = c.az[(size_t) ch] * PI / 180, se = c.el[(size_t) ch] * PI / 180;
        const double d = v[0] * std::sin (sa) * std::cos (se) + v[1] * std::cos (sa) * std::cos (se) + v[2] * std::sin (se);
        double w = 0.5 + 0.5 * d; w *= w; w *= w; w *= w;
        g[ch] = w; tot += w * w;
    }
    const double k = 1.0 / std::sqrt (std::max (1e-30, tot));
    for (int ch = 0; ch < c.nOut; ++ch) g[ch] *= k;
}
// ---- MICS: a stereo microphone setup in place of the head. Each mic: where it stands (right / forward of the listener's
// spot, metres), where it points (degrees from the facing, + right), its pattern as a + (1 - a) cos(angle) (1 omni, 0.5
// cardioid, 0 figure-8: its back lobe is in reverse polarity) and how much of it goes to the left / right output.
enum MicSetup { MicXY, MicORTF, MicNOS, MicAB, MicBlumlein, MicDecca, kMicSetups };
inline juce::StringArray micSetupNames() { return { "XY", "ORTF", "NOS", "AB SPACED", "BLUMLEIN", "DECCA TREE" }; }
// MIC TYPE: IDEAL (the pattern as drawn, flat) or an ESTIMATE of a classic model from its published curves: its tone on axis,
// how its pattern changes from the lows to the highs (large capsules widen in the lows and narrow in the highs; a sphere omni
// beams forward up top), proximity effect, and tube colour. Not captures of real mics: the manual says so.
enum MicType { MicIdeal, MicTube, MicSmooth, MicSmall, MicSphere, MicRibbon, MicDynamic, kMicTypes };
inline juce::StringArray micTypeNames() { return { "IDEAL", "LARGE TUBE", "LARGE SMOOTH", "SMALL CONDENSER", "OMNI SPHERE", "RIBBON", "DYNAMIC" }; }
struct MicTypeSpec
{
    double dA[3];                     // the pattern's a in the low / mid / high band: the setup's a plus these
    struct Eq { int kind; double f, q, db; } eq[3];   // the tone on axis: kind 0 none, 1 low shelf, 2 bell, 3 high shelf
    double prox;                      // proximity effect, x the standard (0: none)
    double tube;                      // even-harmonic colour (0: none)
};
inline const MicTypeSpec& micTypeSpec (int t)
{
    static const MicTypeSpec specs[kMicTypes] = {
        { { 0, 0, 0 },        { { 0, 0, 0, 0 },         { 0, 0, 0, 0 },          { 0, 0, 0, 0 } },          0.0, 0.0  },   // IDEAL
        { { 0.15, 0, -0.2 },  { { 1, 120, 0.7, 1.0 },   { 2, 6000, 1.0, 3.0 },   { 3, 14000, 0.7, -3.0 } }, 1.0, 0.08 },   // LARGE TUBE (U47 / U48 type)
        { { 0.12, 0, -0.15 }, { { 2, 200, 0.8, 1.0 },   { 2, 10000, 0.8, 2.0 },  { 3, 16000, 0.7, -1.5 } }, 1.0, 0.05 },   // LARGE SMOOTH (U67 / C12 type)
        { { 0.05, 0, -0.05 }, { { 1, 70, 0.7, -2.0 },   { 2, 9000, 1.2, 1.5 },   { 0, 0, 0, 0 } },          0.9, 0.0  },   // SMALL CONDENSER (KM84 type)
        { { 0, -0.1, -0.4 },  { { 1, 80, 0.7, -1.0 },   { 3, 4000, 0.7, 5.0 },   { 2, 15000, 1.0, -2.0 } }, 0.0, 0.0  },   // OMNI SPHERE (M50 type)
        { { 0, 0, 0 },        { { 1, 120, 0.7, 2.0 },   { 3, 6000, 0.7, -6.0 },  { 2, 12000, 0.7, -2.0 } }, 1.3, 0.0  },   // RIBBON
        { { 0.1, 0, -0.12 },  { { 1, 150, 0.7, -4.0 },  { 2, 5000, 1.2, 4.0 },   { 3, 11000, 0.7, -8.0 } }, 1.2, 0.0  },   // DYNAMIC (SM57 / 421 type)
    };
    return specs[std::max (0, std::min (kMicTypes - 1, t))];
}
// MIC POSITIONS: MAIN (the setup), OUTRIGGERS (a wide omni pair beside it), AMBIENT (a cardioid pair further back and higher,
// facing away from the stage: mostly the room) and CLOSE (each track's own dry, panned copy, as a spot mic). Each has a
// fader; a position switched off isn't worked out at all.
enum MicPos { PosMain, PosOut, PosAmb, kMicPos };
constexpr int kMaxMics = 7;
struct Mic { double right = 0, fwd = 0, aim = 0, a = 1, toL = 0, toR = 0; double ab[3] { 1, 1, 1 }; int pos = PosMain; double up = 0; double dif[3] { 1, 1, 1 }; };   // ab: the pattern per band; up: metres above the main pair; dif: its share of the diffuse sound per band
struct MicRig
{
    std::array<Mic, kMaxMics> m; int n = 2;
    double norm = 1;      // so a source straight ahead comes out as loud as through the head
    double tailG = 1;     // the diffuse sound's level against that (cardioids and figure-8s hear a third of it; omnis all)
    double tailB[3] { 1, 1, 1 };   // the same per band (the tail's tone through these mics)
    int type = 0;
    double width = 1;     // the tail's left / right difference (coincident pairs: narrower; spaced: as is)
    double tailPos[kMicPos] { 1, 0, 0 };   // each position's share of the tail (mid band; x its fader, added as power)
};
inline double micPattern (double a, double cosAng) { return a + (1.0 - a) * cosAng; }
inline MicRig micRig (int setup, double space, int type = 0, bool outriggers = false, bool ambient = false)
{
    MicRig r; r.type = type; space = std::max (0.1, std::min (6.0, space));
    auto pair = [&] (double half, double aim, double a) { r.m[0] = { -half, 0, -aim, a, 1, 0 }; r.m[1] = { half, 0, aim, a, 0, 1 }; r.n = 2; };
    switch (setup)
    {
        case MicXY:       pair (0.01, 45, 0.5);  r.width = 0.7;  break;            // coincident cardioids at 90 degrees: level only
        case MicORTF:     pair (0.085, 55, 0.5); r.width = 0.85; break;            // 17 cm, 110 degrees (French radio)
        case MicNOS:      pair (0.15, 45, 0.5);  r.width = 0.85; break;            // 30 cm, 90 degrees (Dutch radio)
        case MicAB:       pair (space * 0.5, 0, 1.0); r.width = 1.0; break;        // spaced omnis: time differences, wide
        case MicBlumlein: pair (0.005, 45, 0.0); r.width = 0.9; break;             // crossed figure-8s: the room behind too
        default:          pair (space * 0.5, 30, 1.0);                              // DECCA TREE: outer omnis, and a centre one forward
                          r.m[2] = { 0, space * 0.75, 0, 1.0, 0.7071, 0.7071 }; r.n = 3; r.width = 1.0; break;
    }
    const int nMain = r.n;
    if (outriggers)
    {   // two omnis 2 m outside the main pair, in line with it, angled out
        const double half = std::max (1.0, space) * 0.5 + 2.0;
        r.m[(size_t) r.n++] = { -half, 0, -30, 1.0, 1, 0 }; r.m[(size_t) r.n - 1].pos = PosOut;
        r.m[(size_t) r.n++] = {  half, 0,  30, 1.0, 0, 1 }; r.m[(size_t) r.n - 1].pos = PosOut;
    }
    if (ambient)
    {   // two cardioids 6 m behind and 2 m above the main pair, 3 m apart, facing the back corners
        r.m[(size_t) r.n++] = { -1.5, -6.0, -150, 0.5, 1, 0 }; r.m[(size_t) r.n - 1].pos = PosAmb; r.m[(size_t) r.n - 1].up = 2.0;
        r.m[(size_t) r.n++] = {  1.5, -6.0,  150, 0.5, 0, 1 }; r.m[(size_t) r.n - 1].pos = PosAmb; r.m[(size_t) r.n - 1].up = 2.0;
    }
    const auto& ts = micTypeSpec (type);
    for (int i = 0; i < r.n; ++i)
        for (int b = 0; b < 3; ++b)
        {
            auto& q = r.m[(size_t) i];
            q.ab[b] = q.a < 0.02 ? 0.0 : std::max (0.0, std::min (1.0, q.a + ts.dA[b]));   // (a figure-8 stays one)
        }
    double front = 0, diffuse[3] {}, posDif[kMicPos] {};
    for (int i = 0; i < r.n; ++i)
    {
        auto& q = r.m[(size_t) i];
        for (int b = 0; b < 3; ++b) q.dif[b] = q.ab[b] * q.ab[b] + (1 - q.ab[b]) * (1 - q.ab[b]) / 3.0;   // the pattern's share of sound from all round
        posDif[q.pos] += q.toL * q.toL * q.dif[1];
        if (i >= nMain) continue;                       // (the level and the tail's tone: set by the main pair)
        front += q.toL * micPattern (q.ab[1], std::cos (q.aim * 3.14159265358979 / 180.0));
        for (int b = 0; b < 3; ++b) diffuse[b] += q.toL * q.toL * q.dif[b];
    }
    r.norm = 1.0 / std::max (0.2, front);
    for (int b = 0; b < 3; ++b) r.tailB[b] = std::sqrt (diffuse[b]) * r.norm;
    r.tailG = r.tailB[1];
    for (int p2 = 0; p2 < kMicPos; ++p2) r.tailPos[p2] = std::sqrt (posDif[p2]) * r.norm;
    return r;
}

inline int bits (unsigned x) { int n = 0; while (x) { n += (int) (x & 1u); x >>= 1; } return n; }

// the room's size in metres (width x length x height) for a mode and size; PLATE and SPRING have none (a small nominal box)
inline void roomDims (const RoomSettings& R, double& W, double& L, double& H)
{
    W = 5.5; L = 7.0; H = 3.0;
    switch (R.mode)
    {
        case Chamber: W = 9;  L = 12; H = 5;  break;
        case Hall: case Vintage: W = 24; L = 36; H = 14; break;
        case BloomM: W = 30; L = 44; H = 18; break;
        case Gated:  W = 12; L = 15; H = 6;  break;
        default: break;
    }
    W *= R.size; L *= R.size; H *= R.size;
    if (R.mode != PlateM && R.mode != SpringM)
    {
        if (R.shape == Custom && R.custom.valid()) { W *= R.custom.sw; L *= R.custom.sl; H *= R.custom.sh; }
        else shapeDims (R.shape, W, L, H);
    }
}

// each surface's material as the engine uses it (0 left, 1 right, 2 back, 3 front wall, 4 floor, 5 ceiling): the choice, or
// AUTO's for the mode (the 3D view draws these; the engine works them out the same way)
inline void surfaceMaterials (const RoomSettings& R, int sm[6])
{
    int dw = Drywall, df = Wood, dc = Drywall;
    switch (R.mode)
    {
        case Chamber: dw = Concrete; df = Concrete; dc = Concrete; break;
        case Hall: case Vintage: dw = Plaster; df = Wood; dc = Plaster; break;
        case BloomM: dw = Stone; df = Stone; dc = Plaster; break;
        case Gated: dw = Brick; df = Wood; dc = Drywall; break;
        default: break;
    }
    const int wallM = R.walls >= 0 ? R.walls : dw;
    for (int i = 0; i < 4; ++i) sm[i] = R.wall[i] >= 0 ? R.wall[i] : wallM;
    sm[4] = R.floor >= 0 ? R.floor : df; sm[5] = R.ceiling >= 0 ? R.ceiling : (R.walls >= 0 ? R.walls : dc);
}

// ------------------------------------------------------------------------------------------------------------------------
// The reflection paths a shaped room can have (walls in sequence, up to three), found once per shape and proportion: each
// tried from a grid of source spots round the room; kept with how often it's possible and how long it is. Uniform scaling
// doesn't change which paths exist, so the result is cached by shape and width / length.
struct PlanPath { std::array<int, 3> seq {}; int n = 0; double seen = 0, len = 0; };
inline std::vector<PlanPath> planPaths (const Outline& ol, double W, double L)
{
    static std::mutex mx; static std::map<std::pair<std::string, int>, std::vector<PlanPath>> cache;
    const auto key = std::make_pair (outlineText (ol), (int) std::lround (1000.0 * W / L));
    std::lock_guard<std::mutex> lk (mx);
    auto it = cache.find (key);
    if (it != cache.end()) return it->second;
    const double w = 10.0 * W / L, l = 10.0;                                       // (in a 10 m long copy: proportions only)
    if (cache.size() > 64) cache.clear();                                            // (a drawing session makes many; keep it small)
    const auto ws = planWalls (ol, w, l);
    const int N = (int) ws.size();
    const P2 lis { 0.5 * w, 0.42 * l };
    std::vector<P2> spots;
    for (int i = 0; i < 8; ++i) for (int j = 0; j < 8; ++j) { const P2 p { (i + 0.5) / 8 * w, (j + 0.5) / 8 * l }; if (inside (p, ws)) spots.push_back (keepInside (p, ws, 0.3)); }
    std::vector<PlanPath> out;
    auto tryPath = [&] (const int* sq, int n)
    {
        PlanPath pp; pp.n = n; for (int k = 0; k < n; ++k) pp.seq[(size_t) k] = sq[k];
        int ok = 0; double len = 0;
        for (auto& sp : spots) { P2 im; if (pathOk (sp, lis, sq, n, ws, &im)) { ++ok; len += std::hypot (im.x - lis.x, im.y - lis.y); } }
        if (ok == 0) return;
        pp.seen = ok / (double) spots.size(); pp.len = len / ok / l;              // (length as a share of the room's length)
        out.push_back (pp);
    };
    for (int a = 0; a < N; ++a)
    {
        int s1[1] = { a }; tryPath (s1, 1);
        for (int b = 0; b < N; ++b) if (b != a)
        {
            int s2[2] = { a, b }; tryPath (s2, 2);
            for (int c = 0; c < N; ++c) if (c != b) { int s3[3] = { a, b, c }; tryPath (s3, 3); }
        }
    }
    return cache[key] = out;
}

// ------------------------------------------------------------------------------------------------------------------------
// Core: everything for one room setting and one way of rendering. Built on the message thread (it allocates), run on the
// audio thread.
class Core
{
public:
    static constexpr int kGeomEvery = 64, NL = 16;

    Core (double rate, const RoomSettings& rs, const RenderCfg& rc, const Position& start, const DecayEq& deq, std::atomic<float>* curveOut, EchoSnap* echoOut = nullptr)
        : sr (rate), R (rs), rcfg (rc), curve (curveOut), echo (echoOut)
    {
        nOut = std::max (1, std::min (kMaxCh, rcfg.nOut));
        binaural = rcfg.binaural && nOut == 2 && ! rcfg.classic;
        classic = rcfg.classic;
        mics = rcfg.mic >= 0 && nOut == 2 && ! rcfg.classic;
        if (mics)
        {
            binaural = false; rig = micRig (rcfg.mic, rcfg.micSpace, rcfg.micType, rcfg.micOut, rcfg.micAmb);
            const auto& ts = micTypeSpec (rcfg.micType);
            for (int c = 0; c < 2; ++c)
            {   // the type's tone on the direct sound and on the room, and the tail's own tone through the patterns
                for (int k = 0; k < 3; ++k)
                    for (auto* f : { &micEqD[(size_t) c][(size_t) k], &micEqR[(size_t) c][(size_t) k] })
                    {
                        const auto& e = ts.eq[k];
                        if (e.kind == 1) f->shelfLo (e.f, e.db, sr); else if (e.kind == 2) f->peak (e.f, e.q, e.db, sr); else if (e.kind == 3) f->shelfHi (e.f, e.db, sr); else f->flat();
                    }
                micTailLo[(size_t) c].shelfLo (300, 20 * std::log10 (std::max (1e-3, rig.tailB[0] / rig.tailB[1])), sr);
                micTailHi[(size_t) c].shelfHi (3000, 20 * std::log10 (std::max (1e-3, rig.tailB[2] / rig.tailB[1])), sr);
                micProx[(size_t) c].flat(); micDc[(size_t) c].set (10.0, sr);
            }
            micTube = ts.tube; micProxK = ts.prox;
            double aMean = 0; int nMain = 0; for (int i = 0; i < rig.n; ++i) if (rig.m[(size_t) i].pos == PosMain) { aMean += rig.m[(size_t) i].a; ++nMain; } micDirA = aMean / std::max (1, nMain);
        }
        const auto* M = materials();
        // the room by mode
        double furn = 0.05; int dw = Drywall, df = Wood, dc = Drywall;
        roomDims (R, W, L, H);
        switch (R.mode)
        {
            case Chamber: dw = Concrete; df = Concrete; dc = Concrete; furn = 0.02; break;
            case Hall: case Vintage: dw = Plaster; df = Wood; dc = Plaster; furn = 0.035; break;
            case BloomM: dw = Stone; df = Stone; dc = Plaster; furn = 0.02; break;
            case Gated: dw = Brick; df = Wood; dc = Drywall; furn = 0.03; break;
            default: break;
        }
        const int wallM = R.walls >= 0 ? R.walls : dw;
        const int sm[6] = { R.wall[0] >= 0 ? R.wall[0] : wallM, R.wall[1] >= 0 ? R.wall[1] : wallM, R.wall[2] >= 0 ? R.wall[2] : wallM,
                            R.wall[3] >= 0 ? R.wall[3] : wallM, R.floor >= 0 ? R.floor : df, R.ceiling >= 0 ? R.ceiling : (R.walls >= 0 ? R.walls : dc) };
        for (int i = 0; i < 6; ++i) surf[i] = &M[sm[i]];
        this->furn = furn;
        poly = R.shape != ShoeBox && ! roomless (R.mode);
        outline = outlineOf (R.shape, R.custom);
        double extraA[3] = { 0, 0, 0 };
        double area[6] = { L * H, L * H, W * H, W * H, W * L, W * L }, S = 2 * (W * L + W * H + L * H), V = W * L * H;
        if (poly)
        {   // a shaped room: each wall's area goes to its side's material; the floor and ceiling are the plan's area
            walls = planWalls (outline, W, L);
            const double fa = planArea (walls);
            for (int i = 0; i < 4; ++i) area[i] = 0;
            double per = 0;
            for (auto& w : walls)
            {
                per += w.len;
                if (w.mat >= 0 && w.mat < kMaterials) { const auto& mm = M[w.mat]; extraA[0] += w.len * H * mm.lo; extraA[1] += w.len * H * mm.mid; extraA[2] += w.len * H * mm.hi; }
                else area[w.side] += w.len * H;
            }
            area[4] = area[5] = fa; S = 2 * fa + per * H; V = fa * H;
            planScale = std::cbrt (fa / (W * L));
        }
        roomV = V;
        for (int b = 0; b < 3; ++b)
        {
            double A = extraA[b]; for (int i = 0; i < 6; ++i) A += area[i] * (b == 0 ? surf[i]->lo : b == 1 ? surf[i]->mid : surf[i]->hi);
            const double abar = std::min (0.95, A / S + furn * (b == 0 ? 0.6 : b == 1 ? 1.0 : 1.3));
            const double airM = b == 2 ? 0.0028 : b == 1 ? 0.0007 : 0.0001;
            t60b[b] = 0.161 * V / (-S * std::log (1 - abar) + 4 * airM * V);
        }
        if (R.mode == Gated)  { t60b[0] = 4.5; t60b[1] = 4.0; t60b[2] = 3.0; }
        if (R.mode == BloomM) { t60b[0] = 6.5; t60b[1] = 5.5; t60b[2] = 3.8; }
        if (R.mode == Vintage) { t60b[0] = 3.0; t60b[1] = 2.6; t60b[2] = 1.6; }
        if (R.mode == PlateM || R.mode == SpringM) { t60b[1] = R.mode == PlateM ? 2.2 : 1.8; t60b[0] = t60b[1]; t60b[2] = t60b[1]; }
        if (R.decay > 0) { const double k = R.decay / t60b[1]; for (double& t : t60b) t *= k; }
        noRoom = roomless (R.mode); convOnly = convMode (R.mode);

        // VINTAGE: what the era's machines could do
        if (R.mode == Vintage)
        {
            if (R.era == 78) { vBits = 12; vRate = 20000; vBw = 7000;  vMod = 3;  vModHz = 0.5;  vNoise = -78; vDrive = 1.6; vSpread = 1.5; }
            else if (R.era == 92) { vBits = 16; vRate = 0; vBw = 12500; vMod = 10; vModHz = 0.9; vNoise = -94; vDrive = 1.1; vSpread = 1.0; }
            else { vBits = 14; vRate = 34000; vBw = 10000; vMod = 22; vModHz = 0.65; vNoise = -86; vDrive = 1.3; vSpread = 1.15; }
            for (int c = 0; c < nOut; ++c) for (int i = 0; i < 2; ++i) vOut[(size_t) c][(size_t) i].lp (vBw, i ? 1.31 : 0.54, sr);
        }
        hissRel = std::exp (-1.0 / (0.4 * sr));
        {   // the stage's centre (the tracks' places are measured from it) and the listener; no room (PLATE, SPRING, IR): a 14 m
            // box, as the stage draws it, so moving the listener still moves where the direct sound comes from
            const double bw = noRoom ? 14.0 : W, bl = noRoom ? 14.0 : L;
            ox = bw * 0.5; oy = bl * 0.42; oz = lz = std::min (1.5, H * 0.5);
            lx = bw * std::max (0.03, std::min (0.97, R.lisX)); ly = bl * std::max (0.03, std::min (0.97, R.lisY)); yaw = R.lisTurn;
        }
        if (poly) { const auto p = keepInside ({ lx, ly }, walls, 0.4); lx = p.x; ly = p.y; }
        if (mics)
        {   // the mics at their height, set out round the listener's spot as it faces (kept inside the room)
            lz = std::max (0.4, std::min (H - 0.3, (double) rcfg.micHeight));
            const double yr = yaw * PI / 180, fx = std::sin (yr), fy = std::cos (yr), rx = std::cos (yr), ry = -std::sin (yr);
            for (int i = 0; i < rig.n; ++i)
            {
                const auto& q = rig.m[(size_t) i];
                double px = lx + rx * q.right + fx * q.fwd, py = ly + ry * q.right + fy * q.fwd;
                if (poly) { const auto pp = keepInside ({ px, py }, walls, 0.2); px = pp.x; py = pp.y; }
                else if (! noRoom) { px = std::max (0.2, std::min (W - 0.2, px)); py = std::max (0.2, std::min (L - 0.2, py)); }
                micP[(size_t) i] = { px, py, std::max (0.4, std::min (H - 0.3, lz + q.up)) };
                const double ar = (yaw + q.aim) * PI / 180; micA[(size_t) i] = { std::sin (ar), std::cos (ar), 0.0 };
            }
        }

        // lines (CLASSIC: one set per input side)
        const int maxD = (int) (sr * 1.05);                                 // the room's longest reflection plus the 500 ms pre-delay
        for (int s = 0; s < 2; ++s) { src[s].init (maxD); srcB[s].init (maxD + kGeomEvery); }
        maxTap = (double) srcB[0].mask - 2 - kGeomEvery;          // (a segment's input goes in ahead of its reads: room for that)
        for (int s = 0; s < 2; ++s) { spl1[s].set (400, sr); spl2[s].set (3000, sr); }
        const double base = (R.mode == Hall || R.mode == Vintage || R.mode == BloomM ? 0.045 : R.mode == Gated ? 0.03 : R.mode == Chamber ? 0.028 : 0.017) * R.size * vSpread * planScale;
        static const int primes[NL] = { 1009, 1103, 1213, 1307, 1409, 1511, 1601, 1709, 1801, 1901, 2003, 2111, 2203, 2309, 2411, 2503 };
        for (int k = 0; k < NL; ++k)
        {
            len[(size_t) k] = base * sr * primes[k] / 1700.0;
            line[(size_t) k].init ((int) len[(size_t) k] + 64 + (int) (0.0025 * sr));       // (room for the deepest modulation)
            const double secs = len[(size_t) k] / sr;
            gLo[(size_t) k] = std::pow (10.0, -3.0 * secs / t60b[0]); gMid[(size_t) k] = std::pow (10.0, -3.0 * secs / t60b[1]); gHi[(size_t) k] = std::pow (10.0, -3.0 * secs / t60b[2]);
            mRe[(size_t) k] = std::cos (k * 0.7); mIm[(size_t) k] = std::sin (k * 0.7);
            dampLo[(size_t) k].set (400.0, sr); dampHi[(size_t) k].set (3000.0, sr); bwLP[(size_t) k].set (vBw, sr);
        }
        setMod (0.0, true);
        tailIn.set (9000, sr);
        for (int o = 1; o < 4; ++o) for (int c = 0; c < nOut; ++c) ordF[(size_t) o][(size_t) c].set (14000.0 / std::sqrt ((double) o), sr);
        tailG = (R.mode == Hall || R.mode == Vintage ? 0.42 : 0.55);
        plate.init (sr, t60b[1], 10500, 6500); plateDecay = plate.decay;
        spring.init (sr, t60b[1], R.twang); springG[0] = spring.a.g; springG[1] = spring.b.g;
        gate.init (sr, 260); bloom.init (sr);
        const double scale = std::cbrt (roomV / 115.5);
        for (int c = 0; c < nOut; ++c) dif[(size_t) c].init (sr, scale * (1.0 + 0.06 * (c / 2)), c);

        // the tail's speakers: stereo as before; more speakers each take a different row of the 16 x 16 Hadamard matrix
        // (rows are orthogonal: every speaker gets an uncorrelated tail), scaled so the whole tail is as loud as in stereo
        int j = 0;
        for (int c = 0; c < nOut; ++c)
        {
            if (rcfg.lfe[(size_t) c]) { for (auto& s : tSign[(size_t) c]) s = 0; continue; }
            for (int k = 0; k < NL; ++k) tSign[(size_t) c][(size_t) k] = (bits ((unsigned) ((j + 1) & 15) & (unsigned) k) & 1) ? -1.0f : 1.0f;
            ++j;
        }
        nSpk = std::max (1, j);
        tScale = nOut == 2 ? 1.0 : std::sqrt (2.0 / nSpk);
        for (int c = 0; c < nOut; ++c) lrSide[(size_t) c] = rcfg.lfe[(size_t) c] ? 0 : (rcfg.az[(size_t) c] < -1 ? -1 : rcfg.az[(size_t) c] > 1 ? 1 : 0);
        for (int c = 0; c < nOut; ++c) { if (lrSide[(size_t) c] < 0 && iL < 0 && std::abs (rcfg.el[(size_t) c]) < 1) iL = c; if (lrSide[(size_t) c] > 0 && iR < 0 && std::abs (rcfg.el[(size_t) c]) < 1) iR = c; }

        if (poly) buildPlanImages();
        // the image sources (fixed list: order <= 3, |k| <= 2), per source
        else for (int s = 0; s < (classic ? 2 : 1); ++s)
            for (int i = -3; i <= 3; ++i) for (int jj = -3; jj <= 3; ++jj) for (int k = -2; k <= 2; ++k)
            {
                const int ord = std::abs (i) + std::abs (jj) + std::abs (k);
                if (ord == 0 || ord > (rcfg.eco ? 2 : 3)) continue;
                Img m; m.i = i; m.j = jj; m.k = k; m.order = ord; m.src = s;
                auto hits = [] (int n, int& h0, int& h1) { const int a = std::abs (n); if (n > 0) { h1 = (a + 1) / 2; h0 = a / 2; } else { h0 = (a + 1) / 2; h1 = a / 2; } };
                int hn[6]; hits (i, hn[0], hn[1]); hits (jj, hn[2], hn[3]); hits (k, hn[4], hn[5]);
                double keep = 1.0;
                for (int b = 0; b < 3; ++b)
                {
                    double g = 1.0;
                    for (int w = 0; w < 6; ++w) if (hn[w]) { const double a = b == 0 ? surf[w]->lo : b == 1 ? surf[w]->mid : surf[w]->hi; g *= std::pow (std::sqrt (1.0 - std::min (0.98, a + furn * 0.5)), hn[w]); }
                    m.gb[b] = (float) (g * 0.82);
                }
                for (int w = 0; w < 6; ++w) if (hn[w]) keep *= std::pow (1.0 - surf[w]->scat, hn[w]);
                m.scat = 1.0 - std::pow (keep, 2.0 * R.diffusion);
                m.ordW = (ord == 1 ? 1.0 : ord == 2 ? 0.85 : 0.7);
                m.kSpec = m.ordW * (1 - m.scat); m.kScat = m.ordW * m.scat;
                imgs.push_back (m);
            }
        cur = start; target = start; geometry (true);
        designDecay (deq);
    }

    void setTarget (const Position& p) { target = p; }
    void setMicMix (const float* g) { for (int i = 0; i <= kMicPos; ++i) { posT[i] = g[i]; if (micFirst) posG[i] = g[i]; } micFirst = false; }   // linear: MAIN, OUTRIGGERS, AMBIENT, CLOSE (a new core starts where they are)
    double directGain() const { return gNow; }        // the direct sound's level at this distance (1 / metres, at most 1.6)
    int channels() const { return nOut; }

    // ROOM use (this track): 0 FULL (reflections + tail), 1 EARLY (the reflections only), 2 OFF (placement only). What's off isn't
    // worked out at all (that's the point: a dry placement costs little); each part fades over 20 ms, and a tail that comes
    // back starts from silence
    // 3 TAIL (on a send bus, for tracks set to EARLY): the reflections are worked out (they feed the tail, so it is as loud as in
    // ROOM) but only the tail comes out: no direct sound, no reflections
    void setUse (int u)
    {
        erTarget = u <= 1 || u == 3 ? 1.0 : 0.0; tlTarget = u == 0 || u == 3 ? 1.0 : 0.0; outTarget = u == 3 ? 0.0 : 1.0;
        if (! useSet) { useSet = true; erA = erTarget; tlA = tlTarget; outA = outTarget; tailCold = tlA == 0; }     // (a new core starts as it's set)
    }
    // FREEZE: the tail keeps ringing as it is and takes in nothing new (glides in and out over 60 ms)
    void setFreeze (bool f) { frzTarget = f ? 1.0 : 0.0; }
    // MODULATION (0..1): the tail's lines wobble deeper and faster: a chorus-like, lusher tail. VINTAGE adds it to its era's.
    void setMod (double amt, bool force = false)
    {
        if (! force && amt == modNow) return;
        modNow = amt;
        modDepth = vMod + amt * 44.0 * sr / 48000.0;
        const double hz = vModHz * (1.0 + 3.0 * amt);
        for (int k = 0; k < NL; ++k) { rotC[(size_t) k] = std::cos (2 * PI * hz * (1.0 + 0.13 * k) / sr); rotS[(size_t) k] = std::sin (2 * PI * hz * (1.0 + 0.13 * k) / sr); }
    }

    // the decay EQ, worked into every line's loop filter. Cheap enough for the audio thread (called when it changes).
    // Each node changes a line's loss per pass at its frequency from base to base / multiplier. If the nodes overlap so much that
    // some frequency would lose (almost) nothing per pass, the lengthening is scaled back: the tail never runs away.
    void setDecayEq (const DecayEq& d) { if (! (d == deqNow)) designDecay (d); }

    // what one pass round line k loses at frequency f (dB), as the loop really runs: the three-band split (one-pole crossovers, so
    // the bands overlap), the 3-tap air smoothing,
    // and VINTAGE's bandwidth filter
    double loopDb (int k, double f) const
    {
        using cd = std::complex<double>;
        const double w = 2 * PI * f / sr;
        const cd z1 = std::polar (1.0, -w);
        auto lp1 = [&] (double a) { return (1.0 - a) / (1.0 - a * z1); };
        const cd l1 = lp1 (dampLo[0].a), l2 = lp1 (dampHi[0].a);
        const cd h = gLo[(size_t) k] * l1 + gMid[(size_t) k] * (1.0 - l1) * l2 + gHi[(size_t) k] * (1.0 - l1) * (1.0 - l2);
        double db = 20 * std::log10 (std::abs (h) + 1e-12);
        db += 20 * std::log10 (std::abs (1.0 - 2 * kAir * (1.0 - std::cos (w))));
        if (R.mode == Vintage) db += 20 * std::log10 (std::abs (lp1 (bwLP[0].a)) + 1e-12);
        return db;
    }
    void designDecay (const DecayEq& d)
    {
        deqNow = d;
        const bool hasTail = R.mode != PlateM && R.mode != SpringM && ! convMode (R.mode);
        // what to put in the loop: every band that's on, and BRIGHTNESS as a high shelf
        struct Spec { int type; double f, m, q; };
        std::array<Spec, kDecayBands + 1> sp {}; int n = 0;
        for (auto& b : d.b) if (b.on && b.v != 1.0f) sp[(size_t) n++] = { b.type, b.f, b.v, b.q };
        if (d.bright != 0) sp[(size_t) n++] = { 2, 3500.0, std::pow (2.0, 0.8 * d.bright), 0.7 };
        nDeq = hasTail ? n : 0;
        deqOn = nDeq > 0;
        auto baseDb = [&] (int k, double f) { return loopDb (k, f); };
        auto design = [&] (int k, double scalePos, std::array<Biquad, kDecayBands + 1>& fs)
        {
            auto corr = [&] (double f, double m) { const double c = baseDb (k, f) * (1.0 / std::max (0.05, m) - 1.0); return c > 0 ? c * scalePos : c; };
            for (int i = 0; i < nDeq; ++i)
            {   // a shelf reaches its full gain about an octave past its corner (at the corner it gives half): aim it there
                const auto& x = sp[(size_t) i];
                if (x.type == 0) fs[(size_t) i].shelfLo (x.f, corr (std::max (15.0, x.f / 2.0), x.m), sr);
                else if (x.type == 2) fs[(size_t) i].shelfHi (x.f, corr (std::min (0.45 * sr, x.f * 2.0), x.m), sr);
                else fs[(size_t) i].peak (x.f, x.q, corr (x.f, x.m), sr);
            }
        };
        auto sum = [&] (const std::array<Biquad, kDecayBands + 1>& fs, double f) { double t = 0; for (int i = 0; i < nDeq; ++i) t += fs[(size_t) i].magDb (f, sr); return t; };
        double scalePos = 1.0;
        std::array<Biquad, kDecayBands + 1> ref;
        for (int it = 0; it < 10 && deqOn; ++it)
        {   // check on line 0 (every line has the same proportions): keep at least 15% of the loss everywhere
            design (0, scalePos, ref);
            bool ok = true;
            for (int i = 0; i < 48 && ok; ++i)
            {
                const double f = 20.0 * std::pow (1000.0, i / 47.0), b = baseDb (0, f);
                if (b + sum (ref, f) > 0.15 * b) ok = false;
            }
            if (ok) break;
            scalePos *= 0.75;
        }
        for (int k = 0; k < NL && deqOn; ++k)
        {   // new coefficients, the filters' state stays (no click while a node is dragged)
            std::array<Biquad, kDecayBands + 1> fs; design (k, scalePos, fs);
            for (int j = 0; j < nDeq; ++j) { auto& q = deqF[(size_t) k][(size_t) j]; q.b0 = fs[(size_t) j].b0; q.b1 = fs[(size_t) j].b1; q.b2 = fs[(size_t) j].b2; q.a1 = fs[(size_t) j].a1; q.a2 = fs[(size_t) j].a2; }
        }
        if (curve != nullptr)
            for (int i = 0; i < kCurve; ++i)
            {   // the decay time at each frequency, as the display draws it
                const double f = curveFreq (i);
                double t60 = t60b[1];
                if (hasTail)
                {
                    double net = baseDb (0, f);
                    if (deqOn) { design (0, scalePos, ref); net += sum (ref, f); }
                    t60 = -60.0 * (len[0] / sr) / std::min (-1e-6, net);
                }
                curve[i].store ((float) t60);
            }
    }

    // audio thread, when this core takes over from another: carry on with the input the other has heard, so the direct sound and
    // the reflections continue without a gap (only the tail builds up again). Same sample rate, so the same sizes: no allocation.
    void inherit (const Core& o)
    {
        auto copyLine = [] (Line& to, const Line& from) { if (to.b.size() == from.b.size()) { std::copy (from.b.begin(), from.b.end(), to.b.begin()); to.w = from.w; } };
        for (int s = 0; s < 2; ++s)
        {
            copyLine (src[s], o.src[s]);
            if (srcB[s].b.size() == o.srcB[s].b.size()) { std::copy (o.srcB[s].b.begin(), o.srcB[s].b.end(), srcB[s].b.begin()); srcB[s].w = o.srcB[s].w; }
            spl1[s].y = o.spl1[s].y; spl2[s].y = o.spl2[s].y;
        }
        frz = o.frz;
        cur = o.cur; target = o.target; geometry (true);
    }
    const double* decayBands() const { return t60b; }

    // one block: in (PLACE: the track in mono, inL only; CLASSIC: its left and right) -> the placed sound (direct) and the room
    // (reflections + tail), separately, nOut channels each
    void process (const float* inL, const float* inR, float* const* dir, float* const* room, int n)
    {
        const double frzK = 1.0 - std::exp (-1.0 / (0.06 * sr)), useK = 1.0 - std::exp (-1.0 / (0.02 * sr));
        const int nS = classic ? 2 : 1;
        for (int s0 = 0; s0 < n; )
        {
        if (phase == 0) geometry (false);
        const int seg = std::min (n - s0, kGeomEvery - phase);
        // the segment's input into the band-split line first, then every reflection over the whole segment at once (one
        // reflection at a time: its delay and gain glide in a straight line until the next geometry update, so its reads
        // run in order and its setup is paid once, not once a sample)
        for (int j = 0; j < seg; ++j)
            for (int q = 0; q < nS; ++q)
            {
                const double xq = q == 0 ? inL[s0 + j] : inR[s0 + j];
                const double lo = spl1[q].run (xq), rest = xq - lo, mid = spl2[q].run (rest);
                srcB[q].push ((float) lo, (float) mid, (float) (rest - mid));
            }
        const bool erSeg = ! noRoom && ! convOnly && (erA > 0 || erTarget > 0) && ! (frz > 0.9999 && frzTarget >= 1.0);
        if (erSeg) reflectSegment (seg, phase);
        for (int s = s0; s < s0 + seg; ++s)
        {
            const int js = s - s0, lagB = seg - 1 - js;            // lagB: how far this sample's reads sit behind the band-split line's end
            const double t = (phase + 1) / (double) kGeomEvery; phase = (phase + 1) % kGeomEvery;
            frz += (frzTarget - frz) * frzK;
            const double open = 1.0 - frz;
            erA += (erTarget - erA) * useK; if (erA < 1e-4 && erTarget == 0) erA = 0;
            tlA += (tlTarget - tlA) * useK; if (tlA < 1e-4 && tlTarget == 0) { tlA = 0; tailCold = true; }
            outA += (outTarget - outA) * useK; if (std::abs (outA - outTarget) < 1e-5) outA = outTarget;
            const bool doEr = ! convOnly && (erA > 0 || erTarget > 0), doTail = ! convOnly && (tlA > 0 || tlTarget > 0);
            if (doTail && tailCold) { coldStart(); tailCold = false; }
            double x[2] = { inL[s], classic ? (double) inR[s] : 0.0 };
            for (int q = 0; q < nS; ++q) src[q].push ((float) x[q]);

            // direct (delays and gain glide between geometry updates)
            const double dg = (gPrev + (gNow - gPrev) * t) * (occP + (occN - occP) * t);
            if (classic) for (int c = 0; c < nOut; ++c) dir[c][s] = 0;
            else if (mics)
            {
                for (int i = 0; i <= kMicPos; ++i) posG[i] += (posT[i] - posG[i]) * useK;            // the faders glide (~20 ms)
                double l = 0, r = 0;
                for (int i = 0; i < rig.n; ++i)
                {   // each mic: its path, its pattern per band (the source split in three, as the reflections are), its position's fader
                    const auto& q = rig.m[(size_t) i];
                    const double pg = posG[q.pos]; if (pg < 1e-5) continue;
                    alignas (16) float g[4]; const float tf = (float) t;
                    for (int b = 0; b < 4; ++b) g[b] = mGp[i][b] + (mGn[i][b] - mGp[i][b]) * tf;
                    const double v = srcB[0].tap (std::min (maxTap, mDp[(size_t) i] + (mDn[(size_t) i] - mDp[(size_t) i]) * t) + lagB, g) * pg;
                    l += q.toL * v; r += q.toR * v;
                }
                l = micProx[0].run (rearL.run (airL.run (l * dg))); r = micProx[1].run (rearR.run (airR.run (r * dg)));
                if (posG[kMicPos] > 1e-5)
                {   // CLOSE: the track as a spot mic hears it, dry and panned where it sits; it rides with the direct level, so KEEP
                    // LEVEL holds it steady (and it arrives before the room's mics do, as a spot mic's does)
                    const double c = src[0].tap (1.0) * (gPrev + (gNow - gPrev) * t) * posG[kMicPos];
                    l += c * closeL; r += c * closeR;
                }
                dir[0][s] = (float) l; dir[1][s] = (float) r;
            }
            else if (binaural)
            {
                const double dL = dLp + (dLn - dLp) * t, dR = dRp + (dRn - dRp) * t;
                dir[0][s] = (float) pinL.run (rearL.run (shL.run (airL.run (src[0].tap (dL) * dg))));
                dir[1][s] = (float) pinR.run (rearR.run (shR.run (airR.run (src[0].tap (dR) * dg))));
            }
            else
            {
                const double d = dLp + (dLn - dLp) * t;
                const double v = rearL.run (airL.run (src[0].tap (d) * dg));
                for (int c = 0; c < nOut; ++c) dir[c][s] = (float) (v * (dirGP[(size_t) c] + (dirG[(size_t) c] - dirGP[(size_t) c]) * t));
            }

            // reflections (the pre-delay holds back the whole room, its reflections and its tail, but not the direct sound)
            const double preR = R.predelayMs * sr / 1000.0;
            std::array<double, kMaxCh> e {}, ds {};
            if (! noRoom && open > 1e-4 && doEr && erSeg)
            {
                std::array<std::array<double, kMaxCh>, 4> bus {};
                for (int o = 1; o < 4; ++o) for (int c = 0; c < nOut; ++c) bus[(size_t) o][(size_t) c] = erBus[(size_t) o][(size_t) c][(size_t) js];
                for (int c = 0; c < nOut; ++c) ds[(size_t) c] = erDs[(size_t) c][(size_t) js];
                for (int c = 0; c < nOut; ++c)
                {
                    double y = 0;
                    for (int o = 1; o < 4; ++o) y += ordF[(size_t) o][(size_t) c].run (bus[(size_t) o][(size_t) c]);
                    e[(size_t) c] = (y + dif[(size_t) c].run (ds[(size_t) c])) * open * erA;
                }
            }
            double eSum = 0; for (int c = 0; c < nOut; ++c) eSum += e[(size_t) c];
            eSum *= 2.0 / std::max (2, nSpk);

            std::array<double, kMaxCh> tc {};
            if (doTail)
            {
                // tail
                const double pre = R.predelayMs * sr / 1000.0;
                const double dIn = classic ? 0.5 * (src[0].tap (dirDelay + sr * 0.012 + pre) + src[1].tap (dirDelay + sr * 0.012 + pre)) : src[0].tap (dirDelay + sr * 0.012 + pre);
                double feed = tailIn.run (eSum * 0.5 + 0.35 * dIn);
                if (R.mode == BloomM) feed = bloom.swell (feed) * 0.8 + 0.22 * shimFb;
                feed *= open;
                bool tick = true;
                if (R.mode == Vintage)
                {
                    if (vDrive > 0) feed = std::tanh (feed * vDrive * 3) / (vDrive * 3);
                    if (vRate > 0) { holdPh += vRate / sr; tick = holdPh >= 1.0; if (tick) { holdPh -= 1.0; holdIn = feed; } feed = holdIn; }
                }
                if (R.mode == PlateM || R.mode == SpringM)
                {
                    double tl = 0, tr = 0;
                    const double gap = sr * (R.mode == PlateM ? 0.001 : 0.010);    // PLATE: straight in (its tank adds ~10 ms; a real plate starts at once), SPRING: 10 ms
                    const double pin = classic ? 0.5 * (src[0].tap (dirDelay + gap + pre) + src[1].tap (dirDelay + gap + pre)) : src[0].tap (dirDelay + gap + pre);
                    if (R.mode == PlateM) { plate.decay = plateDecay + frz * (0.9995 - plateDecay); plate.run (0.6 * pin * open, tl, tr); }
                    else { spring.a.g = springG[0] + frz * (1.0 - springG[0]); spring.b.g = springG[1] + frz * (1.0 - springG[1]); spring.run (0.8 * pin * open, tl, tr); }
                    tl *= tailG; tr *= tailG;
                    for (int c = 0; c < nOut; ++c)
                    {
                        const int sd = lrSide[(size_t) c];
                        tc[(size_t) c] = rcfg.lfe[(size_t) c] ? 0.0 : (sd < 0 ? tl : sd > 0 ? tr : 0.7071 * (tl + tr)) * (std::abs (rcfg.az[(size_t) c]) > 100 ? -1.0 : 1.0) * tScale;
                    }
                    if (nOut == 2) { tc[0] = tl; tc[1] = tr; }
                }
                else
                {
                    std::array<double, NL> o {}, h {};
                    for (int k = 0; k < NL; ++k)
                    {   // each line's wobble: a phasor turning at its own rate (vModHz x (1 + 0.13 k)), renormalised now and then
                        const double re = mRe[(size_t) k] * rotC[(size_t) k] - mIm[(size_t) k] * rotS[(size_t) k];
                        mIm[(size_t) k] = mRe[(size_t) k] * rotS[(size_t) k] + mIm[(size_t) k] * rotC[(size_t) k]; mRe[(size_t) k] = re;
                        o[(size_t) k] = line[(size_t) k].tap4 (len[(size_t) k] + modDepth * mIm[(size_t) k]);
                    }
                    if (phase == 0) for (int k = 0; k < NL; ++k) { const double r = 1.0 / std::sqrt (mRe[(size_t) k] * mRe[(size_t) k] + mIm[(size_t) k] * mIm[(size_t) k]); mRe[(size_t) k] *= r; mIm[(size_t) k] *= r; }
                    h = o;
                    for (int st = 1; st < NL; st <<= 1)
                        for (int i = 0; i < NL; i += 2 * st)
                            for (int j = i; j < i + st; ++j) { const double a = h[(size_t) j], b = h[(size_t) (j + st)]; h[(size_t) j] = a + b; h[(size_t) (j + st)] = a - b; }
                    static const double sgn[2][NL] = { { 1,-1, 1, 1,-1, 1,-1,-1, 1, 1,-1, 1,-1, 1, 1,-1 }, { 1, 1,-1, 1, 1,-1,-1, 1,-1, 1, 1,-1, 1,-1, 1, 1 } };
                    for (int k = 0; k < NL; ++k)
                    {
                        const double y = h[(size_t) k] * 0.25;
                        const double lo = dampLo[(size_t) k].run (y), rest = y - lo, mid = dampHi[(size_t) k].run (rest), hi = rest - mid;
                        double fb = lo * gLo[(size_t) k] + mid * gMid[(size_t) k] + hi * gHi[(size_t) k];
                        { auto& z = airZ[(size_t) k]; const double v = kAir * fb + (1 - 2 * kAir) * z[0] + kAir * z[1]; z[1] = z[0]; z[0] = fb; fb = v; }
                        if (deqOn) { auto& fs = deqF[(size_t) k]; for (int j = 0; j < nDeq; ++j) fb = fs[(size_t) j].run (fb); }
                        if (R.mode == Vintage) { fb = bwLP[(size_t) k].run (fb); if (vBits > 0) { const double q = std::pow (2.0, vBits - 1); fb = std::round (fb * q) / q; } }
                        if (frz > 1e-6) fb += frz * (y - fb);              // frozen: the loop keeps everything (the mixing matrix is orthogonal)
                        line[(size_t) k].push ((float) (fb + feed * (k % 2 ? 0.5 : -0.5)));
                    }
                    if (nOut == 2)
                        for (int k = 0; k < NL; ++k) { tc[0] += o[(size_t) k] * sgn[0][k]; tc[1] += o[(size_t) k] * sgn[1][k]; }
                    else
                        for (int c = 0; c < nOut; ++c) { double v = 0; for (int k = 0; k < NL; ++k) v += o[(size_t) k] * tSign[(size_t) c][(size_t) k]; tc[(size_t) c] = v * tScale; }
                    for (int c = 0; c < nOut; ++c) tc[(size_t) c] *= tailG * 0.25;
                    if (R.mode == BloomM) shimFb = bloom.shimmer (0.5 * (tc[0] + tc[(size_t) std::min (1, nOut - 1)])) * 1.4;
                    if (R.mode == Gated)  { double gg = gate.run (x[0] + x[1]); gg += frz * (1.0 - gg); for (int c = 0; c < nOut; ++c) tc[(size_t) c] *= gg * 3.2; }
                    if (R.mode == Vintage)
                    {
                        double lev = 0;
                        for (int c = 0; c < nOut; ++c) { if (vRate > 0) { if (tick) hold[(size_t) c] = tc[(size_t) c]; tc[(size_t) c] = hold[(size_t) c]; } lev += std::abs (tc[(size_t) c]); }
                        // the era's hiss, riding on the tail (it goes quiet with it, so a silent track doesn't hiss)
                        hissEnv = lev > hissEnv ? lev : hissEnv * hissRel;
                        const double nz = std::pow (10.0, vNoise / 20.0) * std::min (1.0, hissEnv * 30.0);
                        for (int c = 0; c < nOut; ++c)
                        {
                            if (rcfg.lfe[(size_t) c]) continue;
                            rng = rng * 1664525u + 1013904223u; tc[(size_t) c] += nz * ((rng >> 8) / 8388608.0 - 1.0);
                            tc[(size_t) c] = vOut[(size_t) c][1].run (vOut[(size_t) c][0].run (tc[(size_t) c]));
                        }
                    }
                }

                double micTail = 1.0;
                if (mics)
                {   // the tail: each position's share (as power: the mics are far apart, so their tails don't add up in phase)
                    double pw = 0; for (int p2 = 0; p2 < kMicPos; ++p2) pw += posG[p2] * posG[p2] * rig.tailPos[p2] * rig.tailPos[p2];
                    micTail = std::sqrt (pw) * rig.tailG / std::max (1e-6, rig.tailPos[PosMain]);
                }
                for (int c = 0; c < nOut; ++c) tc[(size_t) c] *= tlA * micTail;
                if (mics) for (int c = 0; c < 2; ++c) tc[(size_t) c] = micTailHi[(size_t) c].run (micTailLo[(size_t) c].run (tc[(size_t) c]));   // the tail through the patterns per band
            }
            if (iL >= 0 && iR >= 0)
            {   // WIDTH: the tail's left and right (the front pair in surround)
                double mw = 1.0;
                if (mics)
                {   // the main pair's width, opening up as the spaced positions come in
                    const double m2 = posG[PosMain] * posG[PosMain], o2 = posG[PosOut] * posG[PosOut] + posG[PosAmb] * posG[PosAmb];
                    mw = (m2 * rig.width + o2 * 1.1) / std::max (1e-9, m2 + o2);
                }
                const double tm = 0.5 * (tc[(size_t) iL] + tc[(size_t) iR]), ts = 0.5 * (tc[(size_t) iL] - tc[(size_t) iR]) * R.width * mw;
                tc[(size_t) iL] = tm + ts; tc[(size_t) iR] = tm - ts;
            }
            for (int c = 0; c < nOut; ++c) room[c][s] = (float) (e[(size_t) c] * outA + tc[(size_t) c]);
            if (mics && rig.type != MicIdeal)
                for (int c = 0; c < 2; ++c)
                {   // the type's tone (on axis) on both, and a tube's even harmonics on the direct sound (a whisper at normal levels; DC taken out)
                    double d = dir[c][s], r = room[c][s];
                    for (int k = 0; k < 3; ++k) { d = micEqD[(size_t) c][(size_t) k].run (d); r = micEqR[(size_t) c][(size_t) k].run (r); }
                    if (micTube > 0) d = micDc[(size_t) c].run (d + micTube * d * d);     // (the direct sound only: that's where a tube is heard)
                    dir[c][s] = (float) d; room[c][s] = (float) r;
                }
            if (outA < 1) for (int c = 0; c < nOut; ++c) dir[c][s] = (float) (dir[c][s] * outA);
        }
        s0 += seg;
        }
    }

    // the reflections over one segment (seg samples from geometry phase ph0), into erBus (by order) and erDs (the scattered part)
    std::array<std::array<std::array<double, kGeomEvery>, kMaxCh>, 4> erBus {};
    std::array<std::array<double, kGeomEvery>, kMaxCh> erDs {};
    std::array<double, kGeomEvery> erTmp {}, erTmp2 {};
    void reflectSegment (int seg, int ph0)
    {
        for (int o = 1; o < 4; ++o) for (int c = 0; c < nOut; ++c) std::fill_n (erBus[(size_t) o][(size_t) c].begin(), seg, 0.0);
        for (int c = 0; c < nOut; ++c) std::fill_n (erDs[(size_t) c].begin(), seg, 0.0);
        const double preR = R.predelayMs * sr / 1000.0, inv = 1.0 / kGeomEvery;
        // sample j of the segment: t = (ph0 + 1 + j) / kGeomEvery; its reads sit (seg - 1 - j) behind the line's end
        auto lerpAt = [&] (double p, double nw, int j) { return p + (nw - p) * ((ph0 + 1 + j) * inv); };
        if (mics)
        {
            double wL[kMaxMics], wR[kMaxMics]; int on[kMaxMics], nOn = 0, nOnMain = 0;
            for (int pass = 0; pass < 2; ++pass)
                for (int k = 0; k < rig.n; ++k)
                {
                    const auto& q = rig.m[(size_t) k]; const double pg = posG[q.pos];
                    if ((q.pos == PosMain) != (pass == 0) || pg < 1e-5) continue;
                    on[nOn] = k; wL[nOn] = q.toL * pg; wR[nOn] = q.toR * pg; ++nOn;
                    if (pass == 0) ++nOnMain;
                }
            for (auto& m : imgs)
            {
                if (m.gainP <= 1e-6 && m.gain <= 1e-6) continue;
                auto& bL = erBus[(size_t) m.order][0]; auto& bR = erBus[(size_t) m.order][1];
                const int nUse = m.order >= 3 ? nOnMain : nOn;
                bool still = m.gainP == m.gain;
                for (int u = 0; u < nUse && still; ++u) still = m.mdP[on[u]] == m.md[on[u]];
                if (still)
                {   // each mic once into a scratch, then to the left and right buses and the scattered part
                    if (m.gain <= 1e-6) continue;
                    for (int u = 0; u < nUse; ++u)
                    {
                        std::fill_n (erTmp.begin(), seg, 0.0);
                        srcB[0].run (std::min (maxTap, m.md[on[u]] + preR), m.mg[on[u]], (float) m.gain, seg, erTmp.data(), 1.0, erTmp2.data(), 0.0);
                        const double sl = wL[u] * m.kSpec, sr2 = wR[u] * m.kSpec, cl = wL[u] * m.kScat, cr = wR[u] * m.kScat;
                        for (int j = 0; j < seg; ++j) { const double y = erTmp[(size_t) j]; bL[(size_t) j] += y * sl; bR[(size_t) j] += y * sr2; erDs[0][(size_t) j] += y * cl; erDs[1][(size_t) j] += y * cr; }
                    }
                    continue;
                }
                for (int j = 0; j < seg; ++j)
                {
                    const double a = lerpAt (m.gainP, m.gain, j);
                    if (a <= 1e-6) continue;
                    double sL = 0, sR = 0;
                    for (int u = 0; u < nUse; ++u)
                    {
                        const int k = on[u];
                        const double v = srcB[0].tap (std::min (maxTap, lerpAt (m.mdP[k], m.md[k], j) + preR) + (seg - 1 - j), m.mg[k]);
                        sL += wL[u] * v; sR += wR[u] * v;
                    }
                    sL *= a; sR *= a;
                    bL[(size_t) j] += sL * m.kSpec; bR[(size_t) j] += sR * m.kSpec;
                    erDs[0][(size_t) j] += sL * m.kScat; erDs[1][(size_t) j] += sR * m.kScat;
                }
            }
        }
        else if (binaural)
        {
            for (auto& m : imgs)
            {
                if (m.gainP <= 1e-6 && m.gain <= 1e-6) continue;
                auto& bL = erBus[(size_t) m.order][0]; auto& bR = erBus[(size_t) m.order][1];
                const double kSL = m.kSpec * m.shL, kSR = m.kSpec * m.shR, kCL = m.kScat * m.shL, kCR = m.kScat * m.shR;
                if (m.gainP == m.gain && m.dlP == m.dl && m.drP == m.dr)
                {   // still (nothing moving): the fast way
                    srcB[0].run (std::min (maxTap, m.dl + preR), m.gb, (float) m.gain, seg, bL.data(), kSL, erDs[0].data(), kCL);
                    srcB[0].run (std::min (maxTap, m.dr + preR), m.gb, (float) m.gain, seg, bR.data(), kSR, erDs[1].data(), kCR);
                    continue;
                }
                for (int j = 0; j < seg; ++j)
                {
                    const double a = lerpAt (m.gainP, m.gain, j);
                    if (a <= 1e-6) continue;
                    const double lag = seg - 1 - j;
                    const double sL = srcB[0].tap (std::min (maxTap, lerpAt (m.dlP, m.dl, j) + preR) + lag, m.gb) * a,
                                 sR = srcB[0].tap (std::min (maxTap, lerpAt (m.drP, m.dr, j) + preR) + lag, m.gb) * a;
                    bL[(size_t) j] += sL * kSL; bR[(size_t) j] += sR * kSR;
                    erDs[0][(size_t) j] += sL * kCL; erDs[1][(size_t) j] += sR * kCR;
                }
            }
        }
        else
        {
            for (auto& m : imgs)
            {
                if (m.gainP <= 1e-6 && m.gain <= 1e-6) continue;
                auto& bus = erBus[(size_t) m.order];
                bool still = m.gainP == m.gain && m.dlP == m.dl;
                for (int q = 0; q < m.nc && still; ++q) still = m.pgP[q] == m.pg[q];
                if (still)
                {
                    for (int q = 0; q < m.nc; ++q)
                        srcB[m.src].run (std::min (maxTap, m.dl + preR), m.gb, (float) (m.gain * m.pg[q]), seg, bus[(size_t) m.ch[q]].data(), m.kSpec, erDs[(size_t) m.ch[q]].data(), m.kScat);
                    continue;
                }
                for (int j = 0; j < seg; ++j)
                {
                    const double a = lerpAt (m.gainP, m.gain, j);
                    if (a <= 1e-6) continue;
                    const double v = srcB[m.src].tap (std::min (maxTap, lerpAt (m.dlP, m.dl, j) + preR) + (seg - 1 - j), m.gb) * a;
                    for (int q = 0; q < m.nc; ++q)
                    {
                        const double y = v * lerpAt (m.pgP[q], m.pg[q], j);
                        bus[(size_t) m.ch[q]][(size_t) j] += y * m.kSpec; erDs[(size_t) m.ch[q]][(size_t) j] += y * m.kScat;
                    }
                }
            }
        }
    }

    double sr;
    RoomSettings R;
    RenderCfg rcfg;
    double W = 5.5, L = 7, H = 3;

private:
    struct Img
    {
        int i, j, k, order, src = 0; alignas (16) float gb[4] {}; double scat = 0, ordW = 1, kSpec = 1, kScat = 0;
        double gain = 0, gainP = 0, dl = 1, dlP = 1, dr = 1, drP = 1, shL = 1, shR = 1;
        double md[kMaxMics] {}, mdP[kMaxMics] {};                                        // MICS: each mic's delay (now, before)
        alignas (16) float mg[kMaxMics][4] {};                                         //   and gain per band (its pattern x the surfaces)
        int nc = 0; std::array<int, 6> ch {}; std::array<double, 6> pg {}, pgP {};       // panned: the speakers it reaches
        int n = 0; std::array<int, 3> seq {}; double vis = 1, visT = 1;                // a shaped room: the walls in turn, and whether it's possible now
    };
    // ---- a shaped room
    const Material* wallMat (int i) const { const auto& w = walls[(size_t) i]; return w.mat >= 0 && w.mat < kMaterials ? &materials()[w.mat] : surf[w.side]; }
    bool poly = false; Outline outline; std::vector<Wall> walls; double planScale = 1, roomV = 1, occ = 0, occP = 1, occN = 1; int visNext = 0;
    static constexpr int kMaxImgs = 110, kEcoImgs = 44;
    // every reflection worth having in this room: the plan's possible paths (cached per shape), each with the floor / ceiling
    // bounces that keep it within three, ranked by how often it's possible, how loud and how little it's soaked up; the best kept
    void buildPlanImages()
    {
        const auto paths = planPaths (outline, W, L);
        struct Cand { int path; int k; double score; };
        std::vector<Cand> cands;
        auto absorbMid = [&] (const int* sq, int n, int k)
        {
            double g = 1; for (int i = 0; i < n; ++i) g *= std::sqrt (1.0 - std::min (0.98, wallMat (sq[i])->mid + furn * 0.5));
            const int a = std::abs (k); for (int i = 0; i < a; ++i) g *= std::sqrt (1.0 - std::min (0.98, surf[(k > 0) == (i % 2 == 0) ? 5 : 4]->mid + furn * 0.5));
            return g;
        };
        for (int k = -2; k <= 2; ++k) if (k != 0) cands.push_back ({ -1, k, 1e9 });                 // floor and ceiling straight up / down: always
        for (int p = 0; p < (int) paths.size(); ++p)
            for (int k = -2; k <= 2; ++k)
            {
                const auto& pp = paths[(size_t) p];
                if (pp.n + std::abs (k) > 3) continue;
                const double pl = pp.len * L, r = std::sqrt (pl * pl + (k * H) * (k * H));
                if (r / C > 0.45) continue;
                const double ordW = pp.n + std::abs (k) == 1 ? 1.0 : pp.n + std::abs (k) == 2 ? 0.85 : 0.7;
                cands.push_back ({ p, k, pp.seen * ordW * absorbMid (pp.seq.data(), pp.n, k) / std::max (0.5, r) });
            }
        std::sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.score > b.score; });
        if ((int) cands.size() > (rcfg.eco ? kEcoImgs : kMaxImgs)) cands.resize ((size_t) (rcfg.eco ? kEcoImgs : kMaxImgs));
        for (int src = 0; src < (classic ? 2 : 1); ++src)
            for (auto& cd : cands)
            {
                Img m; m.src = src; m.k = cd.k; m.i = m.j = 0;
                if (cd.path >= 0) { const auto& pp = paths[(size_t) cd.path]; m.n = pp.n; m.seq = pp.seq; }
                m.order = m.n + std::abs (m.k);
                // what it bounces off: each wall in turn (its own material), then the floor / ceiling
                std::vector<const Material*> hit;
                for (int i = 0; i < m.n; ++i) hit.push_back (wallMat (m.seq[(size_t) i]));
                { const int a = std::abs (m.k); for (int i = 0; i < a; ++i) hit.push_back (surf[(m.k > 0) == (i % 2 == 0) ? 5 : 4]); }
                double keep = 1.0;
                for (int b = 0; b < 3; ++b)
                {
                    double g = 1.0;
                    for (auto* mt : hit) g *= std::sqrt (1.0 - std::min (0.98, (b == 0 ? mt->lo : b == 1 ? mt->mid : mt->hi) + furn * 0.5));
                    m.gb[b] = (float) (g * 0.82);
                }
                for (auto* mt : hit) keep *= 1.0 - mt->scat;
                m.scat = 1.0 - std::pow (keep, 2.0 * R.diffusion);
                m.ordW = (m.order == 1 ? 1.0 : m.order == 2 ? 0.85 : 0.7);
                m.kSpec = m.ordW * (1 - m.scat); m.kScat = m.ordW * m.scat;
                imgs.push_back (m);
            }
    }
    int nOut = 2, nSpk = 2, iL = -1, iR = -1; bool binaural = true, classic = false, mics = false;
    MicRig rig; std::array<std::array<double, 3>, kMaxMics> micP {}, micA {};
    std::array<double, kMaxMics> mDn {}, mDp {};                    // MICS, the direct sound: each mic's delay (now, before)
    alignas (16) float mGn[kMaxMics][4] {}, mGp[kMaxMics][4] {};    //   and its gain per band (now, before)
    double posT[kMicPos + 1] { 1, 0, 0, 0 }, posG[kMicPos + 1] { 1, 0, 0, 0 };   // the faders (MAIN, OUTRIGGERS, AMBIENT, CLOSE): target, now
    double closeL = 0, closeR = 0;                                  // CLOSE: this track's pan (equal power, from where it sits)
    bool micFirst = true;
    std::array<std::array<Biquad, 3>, 2> micEqD, micEqR; std::array<Biquad, 2> micTailLo, micTailHi, micProx; std::array<OnePoleHP, 2> micDc;
    double micTube = 0, micProxK = 0, micDirA = 1;
    // a mic's take on a sound from (x, y, z), heard at distance ref from the listener's spot: its delay (samples) and gain
    void micHear (int i, double x, double y, double z, double ref, double& del, float* g) const   // g: the gain per band (low, mid, high, 0)
    {
        const auto& P = micP[(size_t) i]; const auto& A = micA[(size_t) i];
        const double vx = x - P[0], vy = y - P[1], vz = z - P[2], r = std::max (0.3, std::sqrt (vx * vx + vy * vy + vz * vz));
        const double c = (vx * A[0] + vy * A[1] + vz * A[2]) / r;
        del = r / C * sr + 1;
        const double k = std::max (0.25, std::min (4.0, ref / r)) * rig.norm;
        for (int b = 0; b < 3; ++b) g[b] = (float) (micPattern (rig.m[(size_t) i].ab[b], c) * k);
        g[3] = 0;
    }
    const Material* surf[6] {};
    double furn = 0.05, t60b[3] { 1, 1, 1 }, lx = 0, ly = 0, lz = 0, ox = 0, oy = 0, oz = 0, yaw = 0, tailG = 0.5, tScale = 1;
    static double wrapDeg (double a) { while (a > 180) a -= 360; while (a <= -180) a += 360; return a; }
    bool noRoom = false;
    double vBits = 0, vRate = 0, vBw = 20000, vMod = 6, vModHz = 0.31, vNoise = -120, vDrive = 0, vSpread = 1.0;
    double modNow = -1, modDepth = 6, frz = 0, frzTarget = 0, plateDecay = 0.5, springG[2] { 0.8, 0.8 };
    double erA = 1, erTarget = 1, tlA = 1, tlTarget = 1, outA = 1, outTarget = 1; bool tailCold = false, useSet = false, convOnly = false;   // outA: the direct sound and reflections in the output (TAIL: 0)
    // a tail coming back after OFF / EARLY: empty lines and filters, so nothing old plays
    void coldStart()
    {
        for (auto& l : line) std::fill (l.b.begin(), l.b.end(), 0.0f);
        for (auto& z : airZ) z = { 0, 0 };
        for (auto& k : dampLo) k.y = 0; for (auto& k : dampHi) k.y = 0; for (auto& k : bwLP) k.y = 0;
        for (auto& fs : deqF) for (auto& q : fs) { q.z1 = 0; q.z2 = 0; }
        tailIn.y = 0; shimFb = 0; hold.fill (0); hissEnv = 0;
        plate.clear(); spring.clear(); bloom.clear();                 // (zeroed in place: nothing allocated on the audio thread)
    }
    Line src[2]; Line3 srcB[2]; OnePoleLP spl1[2], spl2[2];
    std::array<Line, NL> line; std::array<double, NL> len {}, gLo {}, gMid {}, gHi {}, mRe {}, mIm {}, rotC {}, rotS {}; std::array<OnePoleLP, NL> dampLo, dampHi, bwLP;
    OnePoleLP tailIn; std::array<std::array<OnePoleLP, kMaxCh>, 4> ordF;
    std::array<std::array<float, NL>, kMaxCh> tSign {}; std::array<int, kMaxCh> lrSide {};
    static constexpr double kAir = 1.0 / 16;               // a gentle 3-tap smoothing per pass: -2.5 dB at the very top
    std::array<std::array<double, 2>, NL> airZ {};
    std::array<std::array<Biquad, kDecayBands + 1>, NL> deqF; bool deqOn = false; int nDeq = 0; DecayEq deqNow; std::atomic<float>* curve = nullptr; EchoSnap* echo = nullptr; int echoCount = 0;
    Shadow shL, shR; OnePoleLP airL, airR; Biquad rearL, rearR, pinL, pinR;
    std::array<std::array<Biquad, 2>, kMaxCh> vOut; std::array<double, kMaxCh> hold {};
    std::array<double, kMaxCh> dirG {}, dirGP {};
    Plate plate; Spring spring; Gate gate; Bloom bloom; std::array<Diffuser, kMaxCh> dif;
    std::vector<Img> imgs;
    Position cur, target; int phase = 0; double maxTap = 1000;
    double dirDelay = 0, gNow = 0, gPrev = 0, dLn = 1, dLp = 1, dRn = 1, dRp = 1;
    double shimFb = 0, holdIn = 0, holdPh = 0; unsigned rng = 12345;
    double hissEnv = 0, hissRel = 0.9999;

    // every 64 samples: glide the position toward its target (as a direction, so it never swings the long way round),
    // then work out the direct path and every reflection
    void geometry (bool snap)
    {
        // still for two passes in a row (the glide has settled to the last bit) and nowhere new to go: everything this would work
        // out is what it worked out last time, so leave it (a shaped room keeps checking what each reflection can reach)
        if (! snap && ! poly && stillPasses >= 2 && target.az == lastTarget.az && target.el == lastTarget.el && target.dist == lastTarget.dist) return;
        const Position before = cur;
        geometryFull (snap);
        stillPasses = (! snap && cur.az == before.az && cur.el == before.el && cur.dist == before.dist) ? stillPasses + 1 : 0;
        lastTarget = target;
    }
    int stillPasses = 0; Position lastTarget;
    void geometryFull (bool snap)
    {
        auto vec = [] (const Position& p, double v[3]) { const double a = p.az * PI / 180, e = p.el * PI / 180; v[0] = std::sin (a) * std::cos (e); v[1] = std::cos (a) * std::cos (e); v[2] = std::sin (e); };
        double c[3], g[3]; vec (cur, c); vec (target, g);
        const double k = snap ? 1.0 : 1.0 - std::exp (-kGeomEvery / (0.03 * sr));     // ~30 ms glide
        if (c[0] * g[0] + c[1] * g[1] + c[2] * g[2] < -0.98)
        {   // straight to the opposite side: the line between runs through the head, so turn the long way's start by a sideways step
            // (round through the front, or over the top when it's front to back), else it would stay where it is
            double side[3] = { c[1], -c[0], 0 };
            if (side[0] * side[0] + side[1] * side[1] < 1e-6) { side[0] = 0; side[1] = 0; side[2] = 1; }
            if (side[0] * 0 + side[1] * 1 + side[2] * 0 < 0 && side[2] == 0) { side[0] = -side[0]; side[1] = -side[1]; }
            for (int i = 0; i < 3; ++i) c[i] += 0.2 * side[i];
        }
        for (int i = 0; i < 3; ++i) c[i] += (g[i] - c[i]) * k;
        const double nrm = std::sqrt (c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        if (nrm > 1e-6) { for (double& v : c) v /= nrm; cur.az = std::atan2 (c[0], c[1]) * 180 / PI; cur.el = std::asin (std::max (-1.0, std::min (1.0, c[2]))) * 180 / PI; }
        cur.dist += (target.dist - cur.dist) * k;

        // the sources: this track where it's placed, or (CLASSIC) its left and right at -30 / +30 degrees, level, at the distance
        double sp[2][3];
        for (int q = 0; q < (classic ? 2 : 1); ++q)
        {
            double v[3] = { c[0], c[1], c[2] };
            if (classic) { const double a = (q == 0 ? -30.0 : 30.0) * PI / 180; v[0] = std::sin (a); v[1] = std::cos (a); v[2] = 0; }
            double sx = ox + cur.dist * v[0], sy = oy + cur.dist * v[1], sz = oz + cur.dist * v[2];
            if (poly) { const auto p = keepInside ({ sx, sy }, walls, 0.3); sx = p.x; sy = p.y; sz = std::max (0.3, std::min (H - 0.3, sz)); }
            else if (! noRoom) { sx = std::max (0.3, std::min (W - 0.3, sx)); sy = std::max (0.3, std::min (L - 0.3, sy)); sz = std::max (0.3, std::min (H - 0.3, sz)); }
            sp[q][0] = sx; sp[q][1] = sy; sp[q][2] = sz;
        }
        const double dx = sp[0][0] - lx, dy = sp[0][1] - ly, dz = sp[0][2] - lz, d = std::max (0.3, std::sqrt (dx * dx + dy * dy + dz * dz));
        const double saz = wrapDeg (std::atan2 (dx, dy) * 180 / PI - yaw), sel = std::asin (dz / d) * 180 / PI;   // (as the listener faces)
        dirDelay = d / C * sr;
        gPrev = snap ? std::min (1.6, 1.0 / d) : gNow; gNow = std::min (1.6, 1.0 / d);
        // round a corner (a shaped room): the direct sound is heard through the room, 12 dB down and dull (glides over ~10 ms)
        if (poly) { const double t = blocked ({ lx, ly }, { sp[0][0], sp[0][1] }, walls, -1, -1) ? 1.0 : 0.0; occ = snap ? t : occ + (t - occ) * 0.4; }
        occP = snap ? 1.0 - 0.75 * occ : occN; occN = 1.0 - 0.75 * occ;
        const double airFc = std::max (4000.0, std::min (20000.0, 20000.0 / (1.0 + d * 0.06))) * (1.0 - 0.8 * occ); airL.set (std::max (1200.0, airFc), sr); airR.a = airL.a;
        const double rear = 0.5 - 0.5 * std::cos (saz * PI / 180);
        if (mics)
        {   // each mic: its own path to the source, heard through its pattern; a gentle dulling behind, as with speakers
            for (int i = 0; i < rig.n; ++i)
            {
                double del; float g[4]; micHear (i, sp[0][0], sp[0][1], sp[0][2], d, del, g);
                mDp[(size_t) i] = snap ? del : mDn[(size_t) i]; mDn[(size_t) i] = del;
                for (int b = 0; b < 4; ++b) { mGp[i][b] = snap ? g[b] : mGn[i][b]; mGn[i][b] = g[b]; }
            }
            rearL.shelfHi (1800, -4.0 * rear, sr); rearR.shelfHi (1800, -4.0 * rear, sr);
            // proximity effect: directional mics get bass-heavy up close (from 2 m in; a cardioid about +6 dB at 0.5 m, +8 dB at most)
            { const double pn = std::max (-1.0, std::min (1.0, std::sin (saz * PI / 180))); closeL = std::sqrt (0.5 * (1 - pn)); closeR = std::sqrt (0.5 * (1 + pn)); }
            const double prox = micProxK * 16.0 * (1.0 - micDirA) * std::max (0.0, std::min (1.0, (1.0 / d - 0.5) / 2.0));
            for (auto& f : micProx) if (prox > 0.05) f.shelfLo (150, prox, sr); else f.flat();
        }
        else if (binaural)
        {
            const double itd = itdSeconds (saz, sel) * sr;
            dLp = snap ? dirDelay + std::max (0.0, itd) + 1 : dLn; dLn = dirDelay + std::max (0.0, itd) + 1;
            dRp = snap ? dirDelay + std::max (0.0, -itd) + 1 : dRn; dRn = dirDelay + std::max (0.0, -itd) + 1;
            double tL, tR; earAngles (saz, sel, tL, tR); shL.set (tL, sr); shR.set (tR, sr);
            rearL.shelfHi (1800, -9.0 * rear, sr); rearR.shelfHi (1800, -9.0 * rear, sr);
            const double fn = std::max (5000.0, std::min (11000.0, 7000.0 + 45.0 * sel)), depth = -9.0 * (1.0 - std::max (0.0, sel) / 120.0);
            pinL.peak (fn, 2.2, depth, sr); pinR.peak (fn, 2.2, depth, sr);
        }
        else
        {   // speakers: one delay, a gentle dulling behind (speakers can't put it there; a darker sound still reads as further round)
            dLp = snap ? dirDelay + 1 : dLn; dLn = dirDelay + 1;
            rearL.shelfHi (1800, -4.0 * rear, sr);
            double gg[kMaxCh]; panGains (rcfg, saz, sel, gg);
            for (int ch = 0; ch < nOut; ++ch) { dirGP[(size_t) ch] = snap ? gg[ch] : dirG[(size_t) ch]; dirG[(size_t) ch] = gg[ch]; }
        }

        const bool wEcho = echo != nullptr && (snap || ++echoCount % 8 == 0);   // (CLASSIC: its left source)   // the echogram's data, every 512 samples
        if (wEcho) { echo->dirMs.store ((float) (dirDelay / sr * 1000.0), std::memory_order_relaxed); echo->dirG.store ((float) (gNow * occN), std::memory_order_relaxed); if (noRoom) echo->n.store (0); }
        int eN = 0;
        if (noRoom) return;
        if (poly)
        {   // which reflections are possible from where the source is now: a slice of them each update (all on a snap)
            const P2 lisP { lx, ly };
            const int nI = (int) imgs.size(), per = snap ? nI : std::min (nI, 24);
            for (int c2 = 0; c2 < per; ++c2)
            {
                auto& m = imgs[(size_t) ((visNext + c2) % std::max (1, nI))];
                const P2 sP { sp[m.src][0], sp[m.src][1] };
                m.visT = m.n == 0 ? (blocked (lisP, sP, walls, -1, -1) ? 0.0 : 1.0) : (pathOk (sP, lisP, m.seq.data(), m.n, walls) ? 1.0 : 0.0);
            }
            visNext = nI > 0 ? (visNext + per) % nI : 0;
        }
        for (auto& m : imgs)
        {
            const double* s3 = sp[m.src];
            double ix, iy;
            if (poly)
            {
                P2 p { s3[0], s3[1] }; for (int q = 0; q < m.n; ++q) p = reflect (p, walls[(size_t) m.seq[(size_t) q]]);
                ix = p.x; iy = p.y;
                m.vis = snap ? m.visT : m.vis + (m.visT - m.vis) * 0.35;
            }
            else
            {
                ix = (m.i % 2 == 0) ? m.i * W + s3[0] : m.i * W + (W - s3[0]);
                iy = (m.j % 2 == 0) ? m.j * L + s3[1] : m.j * L + (L - s3[1]);
            }
            const double iz = (m.k % 2 == 0) ? m.k * H + s3[2] : m.k * H + (H - s3[2]);
            const double ex = ix - lx, ey = iy - ly, ez = iz - lz, rr = std::sqrt (ex * ex + ey * ey + ez * ez);
            const double gain = (poly ? m.vis : 1.0) * (rr / C > 0.45 ? 0.0 : 1.0 / std::max (0.5, rr) * (rr / C > 0.4 ? (0.45 - rr / C) / 0.05 : 1.0));
            const double iaz = wrapDeg (std::atan2 (ex, ey) * 180 / PI - yaw), iel = std::asin (ez / rr) * 180 / PI, del = rr / C * sr;
            m.gainP = snap ? gain : m.gain; m.gain = gain;
            if (wEcho && m.src == 0 && eN < EchoSnap::N && gain > 1e-5)
            {   // this reflection for the echogram: when, how loud (mid band), off what (a first bounce: its surface and material)
                int side = -1, mat = -1;
                if (poly) { if (m.n == 1 && m.k == 0) { side = walls[(size_t) m.seq[0]].side; mat = (int) (wallMat (m.seq[0]) - materials()); } else if (m.n == 0 && std::abs (m.k) == 1) side = m.k < 0 ? 4 : 5; }
                else if (m.order == 1) side = m.i < 0 ? 0 : m.i > 0 ? 1 : m.j < 0 ? 2 : m.j > 0 ? 3 : m.k < 0 ? 4 : 5;
                if (side >= 4 && mat < 0) mat = (int) (surf[side] - materials()); else if (side >= 0 && mat < 0) mat = (int) (surf[side] - materials());
                echo->ms[(size_t) eN].store ((float) (del / sr * 1000.0 + R.predelayMs), std::memory_order_relaxed);
                echo->g[(size_t) eN].store ((float) (gain * m.gb[1] / 0.82 * m.ordW), std::memory_order_relaxed);
                echo->side[(size_t) eN].store (side, std::memory_order_relaxed); echo->mat[(size_t) eN].store (mat, std::memory_order_relaxed);
                echo->order[(size_t) eN].store (m.order, std::memory_order_relaxed);
                ++eN;
            }
            if (mics)
            {
                for (int k = 0; k < rig.n; ++k)
                {
                    double dk; float gk[4]; micHear (k, ix, iy, iz, rr, dk, gk);
                    m.mdP[k] = snap ? std::min (maxTap, dk) : m.md[k]; m.md[k] = std::min (maxTap, dk);
                    for (int b = 0; b < 4; ++b) m.mg[k][b] = gk[b] * m.gb[b];
                }
            }
            else if (binaural)
            {
                const double it = itdSeconds (iaz, iel) * sr;
                double aL, aR; earAngles (iaz, iel, aL, aR);
                m.dlP = snap ? std::min (maxTap, del + std::max (0.0, it) + 1) : m.dl; m.dl = std::min (maxTap, del + std::max (0.0, it) + 1);
                m.drP = snap ? std::min (maxTap, del + std::max (0.0, -it) + 1) : m.dr; m.dr = std::min (maxTap, del + std::max (0.0, -it) + 1);
                m.shL = 0.35 + 0.65 * (0.5 + 0.5 * std::cos (aL * PI / 180)); m.shR = 0.35 + 0.65 * (0.5 + 0.5 * std::cos (aR * PI / 180));
            }
            else
            {   // the speakers it reaches now or reached before (so its gains glide), quieter than -34 dB left out
                m.dlP = snap ? std::min (maxTap, del + 1) : m.dl; m.dl = std::min (maxTap, del + 1);
                double gg[kMaxCh]; panGains (rcfg, iaz, iel, gg);
                double old[kMaxCh] {};
                if (! snap) for (int q = 0; q < m.nc; ++q) old[m.ch[(size_t) q]] = m.pg[(size_t) q];
                m.nc = 0;
                for (int ch = 0; ch < nOut && m.nc < 6; ++ch)
                    if (gg[ch] > 0.02 || old[ch] > 0.02)
                    {
                        m.ch[(size_t) m.nc] = ch; m.pg[(size_t) m.nc] = gg[ch]; m.pgP[(size_t) m.nc] = snap ? gg[ch] : old[ch]; ++m.nc;
                    }
            }
        }
        if (wEcho) { echo->n.store (eN, std::memory_order_release); echo->version.fetch_add (1); }
    }
};

// ------------------------------------------------------------------------------------------------------------------------
// Engine: the active Core, a new one crossfading in when the room or the rendering changes. build() runs on the message thread.
class Engine
{
public:
    void prepare (double rate, int maxBlock, const RenderCfg& rc)
    {
        sr = rate; blk = maxBlock; render = rc;
        for (auto& v : tmp) v.assign ((size_t) maxBlock, 0.0f);
        delete active; active = new Core (sr, room, render, { posAz.load(), posEl.load(), posDist.load() }, dq, curve.data(), &echoSnap);
        treeE.prepare (sr); treeAmtNow = -1; treeFade = treeOnA.load() ? 1.0 : 0.0; treeLive = treeFade > 0;
        postDirty = true; monoNow = -1; env = 0; duckG = 1; gEnv = 0; gateG = 1; gateHold = 0;   // (a fresh start: the ducker and the gate too)
        sideHP.z1 = sideHP.z2 = 0; for (auto& ch : post) for (auto& q : ch) q.z1 = q.z2 = 0;   // (and the output filters: nothing of the last run leaks in)
        delete pending.exchange (nullptr); delete retired.exchange (nullptr); delete incoming; incoming = nullptr;
        const juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        convA.prepare (spec); convB.prepare (spec); cbA.setSize (2, maxBlock); cbB.setSize (2, maxBlock);
        for (auto* cv : { &convA, &convB })
        {   // a silent kernel to start from: JUCE's convolver passes the input straight through until it holds one, and a new
            // kernel crossfades in from the old one (so from silence, never from the dry track)
            juce::AudioBuffer<float> z (2, 8); z.clear();
            cv->loadImpulseResponse (std::move (z), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        }
        for (auto* v : { &preL, &preR }) v->assign ((size_t) (sr * 0.5) + (size_t) maxBlock + 4, 0.0f);
        preW = 0;
    }
    ~Engine() { stopShaper(); delete active; delete incoming; delete pending.exchange (nullptr); delete retired.exchange (nullptr); }

    // ---- the convolution (IR mode: an imported impulse response; SWELL / REVERSE: the room's own response, reshaped)
    // message thread. IR: the file's audio (1 or 2 channels, any rate); empty: none loaded. The DECAY knob trims it (0: whole)
    void setImportedIR (const juce::AudioBuffer<float>& ir, double irRate) { std::lock_guard<std::mutex> g (shapeLock); irRaw = ir; irRawRate = irRate; irDirty = true; }
    // message thread, every tick: what the convolution should hold now (the shaper thread does the work)
    void updateConv (const RoomSettings& r, const Position& p, const DecayEq& d)
    {
        if (! convMode (r.mode)) { convKind = 0; return; }
        std::lock_guard<std::mutex> g (shapeLock);
        const bool classic = render.classic;
        if (r.mode == IRM)
        {
            preSamples = (int) std::lround (r.predelayMs * 0.001 * sr);
            const double len = r.decay;
            if (irDirty || ! (wantRoom.mode == IRM) || len != irLen || shapedKind != 1)
            { wantRoom = r; irLen = len; irDirty = false; job = 1; startShaper(); }
            return;
        }
        // SWELL / REVERSE: again when the room, the place (PLACE), the length or the way it's rendered changes
        const bool moved = ! classic && (std::abs (p.az - wantPos.az) > 0.5 || std::abs (p.el - wantPos.el) > 0.5 || std::abs (p.dist - wantPos.dist) > 0.02);
        if (! (r == wantRoom) || moved || ! (d == wantDq) || classic != wantClassic || render.binaural != wantBin || shapedKind < 2)
        { wantRoom = r; wantPos = p; wantDq = d; wantClassic = classic; wantBin = render.binaural; job = 2; startShaper(); }
    }
    // REVERSE's latency (samples): the dry and direct sound wait this long, so the swell ends on the hit
    int reverseLatency (const RoomSettings& r) const { return r.mode == ReverseM ? (int) std::lround (shapeLength (r) * sr) : 0; }
    static double shapeLength (const RoomSettings& r) { return juce::jlimit (0.1, 2.0, r.decay > 0 ? r.decay : 1.0); }
    bool convLoaded() const { return convKind.load() != 0; }

    // message thread: a new room, or a new way of rendering (built here, handed to the audio thread)
    void setRoom (const RoomSettings& r)
    {
        widthC = (float) r.width;
        if (r == room) return;
        room = r;
        rebuild();
    }
    // (the channel count must stay: a new layout comes through prepare())
    void setRender (bool binaural, bool classic, bool eco = false, int mic = -1, float micSpace = 2.0f, float micHeight = 2.0f, int micType = 0, bool micOut = false, bool micAmb = false)
    {
        if (render.binaural == binaural && render.classic == classic && render.eco == eco && render.mic == mic && render.micSpace == micSpace && render.micHeight == micHeight && render.micType == micType && render.micOut == micOut && render.micAmb == micAmb) return;
        render.binaural = binaural; render.classic = classic; render.eco = eco; render.mic = mic; render.micSpace = micSpace; render.micHeight = micHeight; render.micType = micType; render.micOut = micOut; render.micAmb = micAmb;
        rebuild();
    }
    const RenderCfg& renderCfg() const { return render; }
    int rebuildCount() const { return nRebuild.load(); }      // (how often the room was rebuilt: tests)
    void collect() { delete retired.exchange (nullptr); }      // message thread: free a core the audio thread is done with
    // audio thread (or before playback): the EQs change in place, no rebuild: dragging a node never restarts the tail
    void setDecayEq (const DecayEq& d) { dq = d; }
    void setPostEq (const PostEq& p) { if (! (p == postNow) || postDirty) { postNow = p; postDirty = false; designPost(); } }
    // any thread: the room's output stage. HEAT: saturation of the reverb (0..1). MONO: the reverb's side below this frequency is
    // folded to mono (<= 20 Hz: off). DUCK: the reverb dips while the key plays (this track, or the sidechain) (0..1, up to -18 dB).
    void setOutput (float heat, float monoHz, float duck) { heatA = heat; monoA = monoHz; duckA = duck; }
    // any thread: TREE, the reverb's width shaped like TARE's TREE (on its front pair): the low mids and the upper mids opened,
    // the top closed, the mids as they are; amount 0..1 takes it from flat to the full shape. MONO < still looks after the lows.
    void setTree (bool on, float amount) { treeOnA = on; treeAmtA = amount; }
    // AUTO GATE: the reverb closes when the key (this track, or the sidechain) drops below thrDb, after a 60 ms hold, over relMs;
    // it opens again within 2 ms. thrDb <= -80: off
    void setGate (float thrDb, float relMs) { gateThrA = thrDb; gateRelA = relMs; }
    void setTail (bool freeze, float mod) { freezeA = freeze; modA = mod; }
    void setUse (int u) { useA = u; }
    void setMicMix (float main, float out, float amb, float close) { micMixA[0] = main; micMixA[1] = out; micMixA[2] = amb; micMixA[3] = close; }   // linear gains
    float duckDb() const { return grA.load(); }             // how far the reverb is ducked now (dB, <= 0)
    double directGain() const { return active != nullptr ? active->directGain() : 1.0; }   // (audio thread)

    // the room's decay time per frequency (seconds, at curveFreq (i)), for the display
    float decayAt (int i) const { return curve[(size_t) i].load(); }
    const EchoSnap& echogram() const { return echoSnap; }

    // any thread: where this track sits (the audio thread glides to it)
    void setPosition (const Position& p) { posAz = (float) p.az; posEl = (float) p.el; posDist = (float) p.dist; }
    const RoomSettings& roomSettings() const { return room; }

    // audio thread. inL / inR: see Core::process; key: what DUCK listens to (mono); dir / room: render.nOut channels each
    void process (const float* inL, const float* inR, const float* key, float* const* dir, float* const* roomOut, int n)
    {
        const Position p { posAz.load(), posEl.load(), posDist.load() };
        if (incoming == nullptr) if (auto* nc = pending.exchange (nullptr)) { if (nc->channels() == active->channels()) { incoming = nc; incoming->inherit (*active); fade = 0; } else retired.store (nc); }
        const bool frz = freezeA.load(); const double md = modA.load();
        const int use = useA.load();
        float mm[kMicPos + 1]; for (int i = 0; i <= kMicPos; ++i) mm[i] = micMixA[i].load();
        for (auto* c : { active, incoming }) if (c != nullptr) { c->setTarget (p); c->setDecayEq (dq); c->setFreeze (frz); c->setMod (md); c->setUse (use); c->setMicMix (mm); }
        const int nch = active->channels();
        active->process (inL, inR, dir, roomOut, n);
        if (incoming != nullptr)
        {
            float* a[kMaxCh]; float* b[kMaxCh];
            for (int c = 0; c < nch; ++c) { a[c] = tmp[(size_t) c].data(); b[c] = tmp[(size_t) (kMaxCh + c)].data(); }
            incoming->process (inL, inR, a, b, n);
            const int len = (int) (0.03 * sr);
            for (int s = 0; s < n; ++s)
            {
                const float w = std::min (1.0f, (float) (fade + s) / (float) len), u = 1.0f - w;
                for (int c = 0; c < nch; ++c) { dir[c][s] = u * dir[c][s] + w * a[c][s]; roomOut[c][s] = u * roomOut[c][s] + w * b[c][s]; }
            }
            fade += n;
            if (fade >= len && retired.load() == nullptr) { retired.store (active); active = incoming; incoming = nullptr; }
        }
        if (use == 0 || use == 3) runConv (inL, inR, roomOut, nch, n);     // (the convolution is the room: not in EARLY or DRY)
        if (postOn)
            for (int c = 0; c < nch; ++c)
            {
                if (render.lfe[(size_t) c]) continue;
                auto& fs = post[(size_t) c];
                for (int s = 0; s < n; ++s) { double v = roomOut[c][s]; for (auto& q : fs) v = q.run (v); roomOut[c][s] = (float) v; }
            }
        outputStage (key, roomOut, nch, n);
    }

private:
    double sr = 0; int blk = 512, fade = 0;
    RoomSettings room; RenderCfg render = RenderCfg::stereo();
    DecayEq dq; PostEq postNow; bool postDirty = true;
    std::array<std::array<Biquad, kPostBands + 3>, kMaxCh> post; bool postOn = false;
    std::array<std::atomic<float>, kCurve> curve {};
    EchoSnap echoSnap;
    std::atomic<float> heatA { 0 }, monoA { 20 }, duckA { 0 }, grA { 0 }, modA { 0 };
    std::atomic<bool> treeOnA { false }; std::atomic<float> treeAmtA { 1 };
    // (no phase floor here: a reverb's left and right are already unrelated, even a little opposed in places, so a floor would narrow the
    // tail or block TREE; and since TREE only changes the sides, the reverb's mono sum is the same either way)
    tw::Engine treeE; float treeAmtNow = -1; double treeFade = 0; bool treeLive = false;
    std::atomic<bool> freezeA { false }; std::atomic<int> useA { 0 }; std::atomic<float> micMixA[kMicPos + 1] { 1.0f, 0.0f, 0.0f, 0.0f };
    float monoNow = -1; Biquad sideHP; double env = 0, duckG = 1, gEnv = 0, gateG = 1; int gateHold = 0;
    std::atomic<float> gateThrA { -100 }, gateRelA { 250 };
    std::atomic<int> nRebuild { 0 };
    void rebuild()
    {
        if (sr <= 0) return;                                    // (not prepared yet: prepare() builds it)
        ++nRebuild;
        delete pending.exchange (new Core (sr, room, render, { posAz.load(), posEl.load(), posDist.load() }, DecayEq {}, curve.data(), &echoSnap));   // (gets the decay EQ on its first block)
        collect();
    }
    void outputStage (const float* key, float* const* out, int nch, int n)
    {
        const double heat = heatA.load(), duck = duckA.load(), gThr = gateThrA.load();
        const bool gateOn = gThr > -80.0;
        const double gAtt = std::exp (-1.0 / (0.0005 * sr)), gEnvRel = std::exp (-1.0 / (0.03 * sr)), gOpen = std::exp (-1.0 / (0.002 * sr)),
                     gClose = std::exp (-1.0 / (std::max (5.0, (double) gateRelA.load()) * 0.001 * sr / 4.6));   // (the release: to -40 dB in relMs)
        const double gThrLin = std::pow (10.0, gThr / 20.0); const int holdN = (int) (0.06 * sr);
        const float mono = monoA.load();
        if (mono != monoNow) { monoNow = mono; if (mono > 20.5f) sideHP.hp (mono, 0.707, sr); }
        const bool treeOn = treeOnA.load(); const float treeAmt = juce::jlimit (0.0f, 1.0f, treeAmtA.load());
        if (treeAmt != treeAmtNow)
        {   // TREE's widths, taken from flat towards the full shape by the amount; the lows stay at 100 % (MONO < does those)
            treeAmtNow = treeAmt; tw::Settings ts; ts.on = true; tw::treeShape (ts);
            for (int k = 0; k < tw::kBands; ++k) ts.width[k] = k == 0 ? 1.0 : 1.0 + treeAmt * (ts.width[k] - 1.0);
            ts.floorOn = false; treeE.set (ts);
        }
        const double treeStep = 1.0 / (0.02 * sr);
        const double att = std::exp (-1.0 / (0.002 * sr)), rel = std::exp (-1.0 / (0.18 * sr)), gs = std::exp (-1.0 / (0.01 * sr));
        const double k = 1.0 + 8.0 * heat, comp = 1.0 + 0.35 * heat;      // drive; and a little make-up so HEAT isn't just quieter
        // MONO <: on the front left / right pair
        int iL = -1, iR = -1;
        for (int c = 0; c < nch; ++c) { if (render.az[(size_t) c] < -1 && iL < 0 && render.el[(size_t) c] == 0 && ! render.lfe[(size_t) c]) iL = c; if (render.az[(size_t) c] > 1 && iR < 0 && render.el[(size_t) c] == 0 && ! render.lfe[(size_t) c]) iR = c; }
        double grMin = 0;
        for (int s = 0; s < n; ++s)
        {
            if (heat > 0.001) for (int c = 0; c < nch; ++c) out[c][s] = (float) (std::tanh (k * out[c][s]) / k * comp);
            if (mono > 20.5f && iL >= 0 && iR >= 0)
            {
                const double l = out[iL][s], r = out[iR][s], m = 0.5 * (l + r), sd = sideHP.run (0.5 * (l - r));
                out[iL][s] = (float) (m + sd); out[iR][s] = (float) (m - sd);
            }
            if ((treeOn || treeFade > 0) && iL >= 0 && iR >= 0)
            {   // TREE: only the tail's side, so its mono sum never changes; switched in and out over 20 ms
                treeFade = treeOn ? std::min (1.0, treeFade + treeStep) : std::max (0.0, treeFade - treeStep);
                const double l = out[iL][s], r = out[iR][s], m = 0.5 * (l + r), sd = 0.5 * (l - r), s2 = treeE.process (m, sd);
                const double so = sd + treeFade * (s2 - sd);
                out[iL][s] = (float) (m + so); out[iR][s] = (float) (m - so); treeLive = true;
            }
            if (duck > 0.001)
            {
                const double a = std::abs ((double) key[s]);
                env = a > env ? a + att * (env - a) : a + rel * (env - a);
                const double lev = 20 * std::log10 (env + 1e-9);
                const double target = std::pow (10.0, -18.0 * duck * std::max (0.0, std::min (1.0, (lev + 40.0) / 30.0)) / 20.0);
                duckG = target + gs * (duckG - target);
                for (int c = 0; c < nch; ++c) out[c][s] = (float) (out[c][s] * duckG);
                grMin = std::min (grMin, 20 * std::log10 (duckG));
            }
            if (gateOn)
            {
                const double a = std::abs ((double) key[s]);
                gEnv = a > gEnv ? a + gAtt * (gEnv - a) : a + gEnvRel * (gEnv - a);
                if (gEnv >= gThrLin) gateHold = holdN; else if (gateHold > 0) --gateHold;
                const double target = gateHold > 0 ? 1.0 : 0.0;
                gateG = target + (target > gateG ? gOpen : gClose) * (gateG - target);
                for (int c = 0; c < nch; ++c) out[c][s] = (float) (out[c][s] * gateG);
            }
            else gateG = 1;
        }
        grA = (float) grMin;
        if (! treeOn && treeFade <= 0 && treeLive) { treeE.reset(); treeLive = false; }     // (off: the next time it starts from silence)
    }
    void designPost()
    {   // low cut, the bands, brightness, high cut
        const auto& p = postNow;
        std::array<Biquad, kPostBands + 3> q;
        if (p.lowCut > 20.5f) q[0].hp (p.lowCut, 0.707, sr); else q[0].flat();
        for (int i = 0; i < kPostBands; ++i)
        {
            const auto& b = p.b[(size_t) i]; auto& f = q[(size_t) i + 1];
            if (! b.on || b.v == 0) f.flat();
            else if (b.type == 0) f.shelfLo (b.f, b.v, sr); else if (b.type == 2) f.shelfHi (b.f, b.v, sr); else f.peak (b.f, b.q, b.v, sr);
        }
        if (p.bright != 0) q[kPostBands + 1].shelfHi (2500, 6.0 * p.bright, sr); else q[kPostBands + 1].flat();
        if (p.highCut < 19900.0f && p.highCut < 0.45f * sr) q[kPostBands + 2].lp (p.highCut, 0.707, sr); else q[kPostBands + 2].flat();
        postOn = false;
        for (size_t i = 0; i < q.size(); ++i)
        {
            for (auto& ch : post) { auto* b = &ch[i]; b->b0 = q[i].b0; b->b1 = q[i].b1; b->b2 = q[i].b2; b->a1 = q[i].a1; b->a2 = q[i].a2; }
            postOn = postOn || ! q[i].isFlat();
        }
    }
    std::atomic<float> posAz { 0 }, posEl { 0 }, posDist { 2 };
    Core* active = nullptr; Core* incoming = nullptr;
    std::atomic<Core*> pending { nullptr }, retired { nullptr };
    std::array<std::vector<float>, 2 * kMaxCh> tmp;

    // ---- the convolution
    juce::dsp::Convolution convA, convB;                     // B: CLASSIC's right input (SWELL / REVERSE are true stereo there)
    juce::AudioBuffer<float> cbA, cbB;
    std::vector<float> preL, preR; int preW = 0;             // IR mode's pre-delay (the shaped kernels carry their own)
    std::atomic<int> convKind { 0 }, preSamples { 0 }; int convWarm = 0;       // 0 off, 1 IR (stereo in), 2 shaped (one input), 3 shaped true stereo
    std::atomic<float> widthC { 1.0f };
    // the shaper thread's work order (under shapeLock)
    std::mutex shapeLock; int job = 0, shapedKind = 0; bool irDirty = false, wantClassic = false, wantBin = true;
    RoomSettings wantRoom; Position wantPos; DecayEq wantDq; double irLen = -1;
    juce::AudioBuffer<float> irRaw; double irRawRate = 48000;
    struct Shaper : juce::Thread { Engine& e; explicit Shaper (Engine& en) : juce::Thread ("AZIMOTH shaper"), e (en) {} void run() override { e.shaperLoop(); } };
    std::unique_ptr<Shaper> shaper;
    void startShaper() { if (shaper == nullptr) { shaper = std::make_unique<Shaper> (*this); shaper->startThread (juce::Thread::Priority::low); } shaper->notify(); }
    void stopShaper() { if (shaper != nullptr) { shaper->signalThreadShouldExit(); shaper->notify(); shaper->stopThread (4000); shaper.reset(); } }

    void shaperLoop()
    {
        while (! shaper->threadShouldExit())
        {
            int j; RoomSettings r; Position p; DecayEq d; bool classic, bin; juce::AudioBuffer<float> raw; double rawRate, len;
            {
                std::lock_guard<std::mutex> g (shapeLock);
                j = job; job = 0; r = wantRoom; p = wantPos; d = wantDq; classic = wantClassic; bin = wantBin; len = irLen;
                if (j == 1) { raw = irRaw; rawRate = irRawRate; }
            }
            if (j == 1) buildIR (raw, rawRate, len, r);
            else if (j == 2) buildShaped (r, p, d, classic, bin);
            else shaper->wait (-1);
        }
    }
    // IR mode: the file as it is (two channels), cut to DECAY seconds with a fade over its last 30% (0: the whole file)
    void buildIR (juce::AudioBuffer<float> raw, double rate, double len, const RoomSettings& r)
    {
        if (raw.getNumSamples() < 8) { convKind = 0; std::lock_guard<std::mutex> g (shapeLock); shapedKind = 1; return; }
        juce::AudioBuffer<float> k (2, raw.getNumSamples());
        for (int c = 0; c < 2; ++c) k.copyFrom (c, 0, raw, std::min (c, raw.getNumChannels() - 1), 0, raw.getNumSamples());
        if (len > 0)
        {
            const int n = std::max (16, std::min (k.getNumSamples(), (int) (len * rate))), f0 = (int) (n * 0.7);
            k.setSize (2, n, true);
            for (int i = f0; i < n; ++i) { const float g = 0.5f + 0.5f * std::cos ((float) (i - f0) / (float) (n - f0) * juce::MathConstants<float>::pi); for (int c = 0; c < 2; ++c) k.setSample (c, i, k.getSample (c, i) * g); }
        }
        preSamples = (int) std::lround (r.predelayMs * 0.001 * sr);
        convA.loadImpulseResponse (std::move (k), rate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
        { std::lock_guard<std::mutex> g (shapeLock); shapedKind = 1; }
        convKind = 1;
    }
    // SWELL / REVERSE: the room (as HALL, long enough to fill the length) answering a click, its decay flattened, then a rising
    // envelope over the length and a quick cut. SWELL rises from the hit (x^2); REVERSE rises like a decay played backwards
    // (from -40 dB) and the processor delays the dry sound by the length, so the rise ends on the hit.
    void buildShaped (const RoomSettings& r0, const Position& p, const DecayEq& d, bool classic, bool bin)
    {
        const double len = shapeLength (r0);
        RoomSettings r = r0; r.mode = Hall; r.decay = std::max (2.0, len * 1.6); r.predelayMs = 0;
        RenderCfg rc = RenderCfg::stereo(); rc.binaural = bin; rc.classic = classic;
        // (the kernel is made from the room's diffuse part, from 30 ms on: its colour and spread, without the first reflections' spikes)
        const int pre = (int) std::lround (r0.predelayMs * 0.001 * sr), n = (int) (len * sr), off = (int) (0.03 * sr), cap = n + off + (int) (0.02 * sr);
        auto capture = [&] (int side) -> juce::AudioBuffer<float>
        {   // the room's answer to a click on the input (side 0: left / the track, 1: right)
            Core core (sr, r, rc, p, d, nullptr);
            juce::AudioBuffer<float> out (2, cap); out.clear();
            std::vector<float> inL (512, 0.0f), inR (512, 0.0f), dL (512), dR (512), rL (512), rR (512);
            float* dir[2] = { dL.data(), dR.data() }; float* room[2] = { rL.data(), rR.data() };
            for (int s0 = 0; s0 < cap && ! shaper->threadShouldExit(); s0 += 512)
            {
                const int m = std::min (512, cap - s0);
                std::fill (inL.begin(), inL.end(), 0.0f); std::fill (inR.begin(), inR.end(), 0.0f);
                if (s0 == 0) (side == 0 ? inL : inR)[0] = 1.0f;
                core.process (inL.data(), inR.data(), dir, room, m);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, s0, room[c], m);
            }
            return out;
        };
        auto shape = [&] (juce::AudioBuffer<float> h) -> juce::AudioBuffer<float>
        {
            double e0 = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) e0 += (double) h.getSample (c, i) * h.getSample (c, i);
            for (int c = 0; c < 2; ++c) { auto* d = h.getWritePointer (c); std::memmove (d, d + off, sizeof (float) * (size_t) (cap - off)); std::fill (d + cap - off, d + cap, 0.0f); }
            // the decay flattened: divided by its own envelope (10 ms windows, both channels), but never boosted beyond 20 dB, so the
            // room's first reflections (in a still quiet window) don't jump out as a click
            const int w = std::max (16, (int) (0.01 * sr)); std::vector<double> envv ((size_t) cap, 0.0);
            double peak = 0;
            for (int i = 0; i < cap; i += w)
            {
                double sum = 0; const int e = std::min (cap, i + w);
                for (int c = 0; c < 2; ++c) for (int k = i; k < e; ++k) sum += (double) h.getSample (c, k) * h.getSample (c, k);
                const double rms = std::sqrt (sum / (2.0 * (e - i))); for (int k = i; k < e; ++k) envv[(size_t) k] = rms; peak = std::max (peak, rms);
            }
            juce::AudioBuffer<float> k (2, n + pre); k.clear();
            const double floorv = peak * 0.1, fade = 0.015 * sr;
            for (int i = 0; i < n; ++i)
            {
                const double x = (i + 0.5) / n;
                double g = r0.mode == SwellM ? x * x : std::pow (10.0, -2.0 * (1.0 - x));
                if (i > n - fade) g *= (n - i) / fade;                                    // the cut
                if (r0.mode == SwellM && i < 0.004 * sr) g *= i / (0.004 * sr);          // (no click at the start)
                const double flat = 1.0 / std::max (floorv, envv[(size_t) i]);
                for (int c = 0; c < 2; ++c) k.setSample (c, i + pre, (float) (h.getSample (c, i) * flat * g));
            }
            // as loud as the room's own first <length> was
            double e1 = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < n + pre; ++i) e1 += (double) k.getSample (c, i) * k.getSample (c, i);
            if (e1 > 0) k.applyGain ((float) std::sqrt (e0 / e1));
            return k;
        };
        auto a = shape (capture (0));
        if (shaper->threadShouldExit()) return;
        convA.loadImpulseResponse (std::move (a), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        if (classic) { auto b = shape (capture (1)); convB.loadImpulseResponse (std::move (b), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no); }
        { std::lock_guard<std::mutex> g (shapeLock); shapedKind = classic ? 3 : 2; }
        convKind = classic ? 3 : 2;
    }
    // audio thread: the convolution into the room output (WIDTH on its left / right, then onto the speakers as the tail goes)
    void runConv (const float* inL, const float* inR, float* const* out, int nch, int n)
    {
        const int kind = convKind.load();
        if (kind == 0 || n > cbA.getNumSamples()) return;
        float* a0 = cbA.getWritePointer (0); float* a1 = cbA.getWritePointer (1);
        if (kind == 1)
        {   // IR: the pre-delay first (CLASSIC: left and right in; PLACE: the track)
            const int len = (int) preL.size(), pd = std::min (preSamples.load(), len - n - 2);
            for (int s = 0; s < n; ++s)
            {
                preL[(size_t) preW] = inL[s]; preR[(size_t) preW] = render.classic ? inR[s] : inL[s];
                const int rd = (preW - pd + len) % len; a0[s] = preL[(size_t) rd]; a1[s] = preR[(size_t) rd];
                preW = (preW + 1) % len;
            }
        }
        else for (int s = 0; s < n; ++s) a0[s] = a1[s] = inL[s];
        {   juce::dsp::AudioBlock<float> b (cbA); auto sb = b.getSubBlock (0, (size_t) n); convA.process (juce::dsp::ProcessContextReplacing<float> (sb)); }
        if (convA.getCurrentIRSize() <= 0) { convWarm = 0; return; }      // (nothing loaded yet: it would be the dry track)
        // the first kernel after none: JUCE crossfades in from passing the input straight through, so the first 0.1 s stays
        // silent and the next 50 ms fade in
        const int hold = (int) (0.1 * sr), ramp = (int) (0.05 * sr), w0 = convWarm;
        convWarm = std::min (hold + ramp, convWarm + n);
        if (kind == 3)
        {
            float* b0 = cbB.getWritePointer (0); float* b1 = cbB.getWritePointer (1);
            for (int s = 0; s < n; ++s) b0[s] = b1[s] = inR[s];
            juce::dsp::AudioBlock<float> b (cbB); auto sb = b.getSubBlock (0, (size_t) n); convB.process (juce::dsp::ProcessContextReplacing<float> (sb));
            if (convB.getCurrentIRSize() > 0) for (int s = 0; s < n; ++s) { a0[s] += b0[s]; a1[s] += b1[s]; }
        }
        const float w = widthC.load();
        int nSpk = 0; for (int c = 0; c < nch; ++c) if (! render.lfe[(size_t) c]) ++nSpk;
        const float sc = nch == 2 ? 1.0f : std::sqrt (2.0f / (float) std::max (1, nSpk));
        for (int s = 0; s < n; ++s)
        {
            const float wg = w0 >= hold + ramp ? 1.0f : juce::jlimit (0.0f, 1.0f, (float) (w0 + s - hold) / (float) ramp);
            const float m = 0.5f * (a0[s] + a1[s]) * wg, sd = 0.5f * (a0[s] - a1[s]) * w * wg, l = m + sd, r = m - sd;
            if (nch == 2) { out[0][s] += l; out[1][s] += r; continue; }
            for (int c = 0; c < nch; ++c)
            {
                if (render.lfe[(size_t) c]) continue;
                const float az = render.az[(size_t) c];
                out[c][s] += sc * (az < -1 ? l : az > 1 ? r : 0.7071f * (l + r)) * (std::abs (az) > 100 ? -1.0f : 1.0f);
            }
        }
    }
};
} // namespace az
