// T-MINUS: what the window shows, worked out from the build's progress and the song position. Plain C++ (no JUCE),
// shared by the window, the tests and (later) the engine.
//
//   * Drop markers sit at song positions in quarter notes (ppq), so a tempo change keeps them on their bar.
//   * Each marker has a mode (BUILD, EXIT, FALL), a HOLD before it and what happens AT ZERO.
//   * The next marker is the first one after the play position; T- counts the bars and beats to it.
//   * After the position passes a marker, the window plays that marker's zero animation for kZeroSeconds.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace tminus
{
enum Mode { Build = 0, Exit = 1, Fall = 2 };
enum Hold { HoldOff = 0, HoldEighth = 1, HoldQuarter = 2 };
enum AtZero { Cut = 0, Wash = 1, Carry = 2 };
inline const char* modeName (int m) { return m == Exit ? "EXIT" : m == Fall ? "FALL" : "BUILD"; }
inline const char* holdName (int h) { return h == HoldEighth ? "1/8" : h == HoldQuarter ? "1/4" : "OFF"; }
inline const char* zeroName (int z) { return z == Wash ? "WASH" : z == Carry ? "CARRY" : "CUT"; }

constexpr int kMaxMarkers = 8;
constexpr double kZeroSeconds = 3.2;     // how long the zero animation plays after a marker is passed

struct Marker { double ppq = 0; int mode = Build, hold = HoldOff, zero = Cut; };

// the host's song position (from the play head)
struct Position
{
    bool has = false, playing = false;
    double ppq = 0, bpm = 120, barStartPpq = 0;
    int num = 4, den = 4;
    double barLen() const { return std::max (0.25, num * 4.0 / std::max (1, den)); }                // quarter notes in a bar
    double beatLen() const { return 4.0 / std::max (1, den); }
    double barNumber (double q) const { return 1.0 + q / barLen(); }                                     // bar 1 starts at ppq 0
    double snapToBar (double q) const { const double b = barLen(); return std::max (0.0, std::round (q / b) * b); }
    double secondsPerQuarter() const { return 60.0 / std::max (20.0, bpm); }
};

// "1:04.2" for a song position
inline std::string clockText (double seconds)
{
    if (seconds < 0) seconds = 0;
    const int m = (int) (seconds / 60.0); const double s = seconds - m * 60.0;
    char b[32]; std::snprintf (b, sizeof (b), "%d:%04.1f", m, s); return b;
}

// the marker the count runs to: the first after the position (or -1)
inline int nextMarker (const std::vector<Marker>& ms, double ppq)
{
    for (int i = 0; i < (int) ms.size(); ++i) if (ms[(size_t) i].ppq > ppq + 1e-6) return i;
    return -1;
}
// the marker just passed, while its zero animation plays (or -1); z gets the seconds since it
inline int justPassed (const std::vector<Marker>& ms, const Position& p, double& z)
{
    z = -1;
    if (! p.has) return -1;
    for (int i = (int) ms.size() - 1; i >= 0; --i)
    {
        const double d = p.ppq - ms[(size_t) i].ppq;
        if (d >= -1e-6)
        {
            const double secs = d * p.secondsPerQuarter();
            if (secs < kZeroSeconds) { z = std::max (0.0, secs); return i; }
            return -1;
        }
    }
    return -1;
}
// T- text: bars and beats left, rounded up to the beat ("T–03.2"); 00.0 at zero
inline std::string countText (double ppqLeft, const Position& p)
{
    if (ppqLeft <= 1e-6) return "00.0";
    const int beatsPerBar = std::max (1, p.num);
    const int beats = (int) std::ceil (ppqLeft / p.beatLen() - 1e-6);
    char b[32]; std::snprintf (b, sizeof (b), "T\xe2\x80\x93%02d.%d", std::min (99, beats / beatsPerBar), beats % beatsPerBar);
    return b;
}

// ---- the scene: everything the launch window draws, for a mode, the build's progress p (0..1, THRUST) and z
struct Scene
{
    float rocketY = 0, scale = 1, padY = 0, armRot = 0, flameH = 0, flameW = 0, flameTop = 300, shake = 0;
    float smoke = 0, stars = 0, streak = 0, dark = 0, glow = 0, bDrop = 0, bRot = 0, bOp = 1, legRot = 0, reGlow = 0;
    float flash = 0, ring = -1, dust = -1, glint = 0, glintB = 0;
    std::string word, status, zeroLabel = "ZERO \xc2\xb7 THE DROP";
};

inline Scene scene (int mode, double pIn, double z)
{
    const bool up = z >= 0; const float p = (float) std::clamp (pIn, 0.0, 1.0);
    auto c = [] (double x) { return (float) std::clamp (x, 0.0, 1.0); };
    Scene o;
    o.armRot = (p > 0.5f || up) ? -70.0f : 0.0f; o.smoke = 0.1f + 0.9f * p; o.stars = 0.25f + 0.75f * p; o.glow = 0.1f + 0.9f * p;
    if (mode == Build)
    {
        o.flameH = up ? (float) std::min (300.0, 54 + z * 500) : 8 + 60 * std::pow (p, 1.3f); o.flameW = up ? 46 : 18 + 22 * p; o.shake = up ? 4 : 3 * p * p;
        o.status = p < 0.25f ? "STANDBY" : p < 0.55f ? "FUELING" : p < 0.85f ? "IGNITION SEQUENCE" : "MAIN ENGINE START";
        if (up) { const float u = c (z / 2.4); o.rocketY = -760 * std::pow (u, 2.2f); o.smoke = 1; o.glow = std::max (0.3f, 1 - (float) z / 3); o.word = "LIFTOFF"; o.flash = c (1 - z / 1.6); o.ring = c (z / 1.1); o.status = "LIFTOFF"; }
    }
    else if (mode == Exit)
    {
        o.padY = 470 * std::pow (p, 0.7f); o.rocketY = -40 - 150 * p; o.scale = 1 - 0.72f * p; o.dark = 0.7f * p; o.streak = c ((p - 0.1) / 0.5);
        o.stars = 0.5f + 0.5f * p; o.smoke = 0.5f * (1 - p); o.glow = 0.5f * (1 - p); o.armRot = -70; o.flameH = 70; o.flameW = 30; o.shake = 1.6f * (1 - p);
        if (p > 0.55f) { const float s = c ((p - 0.55) / 0.3); o.bDrop = s * 420; o.bRot = s * 28; o.bOp = 1 - s; o.flameTop = 156; o.flameH = 44; o.flameW = 20; }
        o.status = p < 0.3f ? "MAX Q" : p < 0.55f ? "STAGING" : p < 0.85f ? "ORBIT INSERTION" : "ESCAPE BURN"; o.zeroLabel = "ZERO \xc2\xb7 GONE INTO DEEP SPACE";
        if (up)
        {
            const float u = c (z / 1.8); o.padY = 500; o.rocketY = -190 - 160 * u; o.scale = 0.28f * (1 - u); o.flameH = 44 * (1 - u); o.bOp = 0; o.smoke = 0; o.glow = 0;
            o.word = "ESCAPE"; o.flash = 0.5f * c (1 - z / 1.4); o.glint = (z > 1.5 && z < 2.7) ? (float) std::sin (3.14159265 * (z - 1.5) / 1.2) : 0; o.status = "ESCAPE";
        }
        o.glintB = 70 - o.rocketY + 150 * std::max (o.scale, 0.02f);
    }
    else
    {
        const float e = 1 - (1 - p) * (1 - p);
        o.rocketY = -(1 - e) * 480; o.scale = 0.35f + 0.65f * e; o.armRot = -70; o.stars = 0.6f;
        o.reGlow = p < 0.55f ? (float) std::sin (3.14159265 * p / 0.55) : 0;
        const float b = c ((p - 0.55) / 0.4); o.flameH = p > 0.55f ? 20 + 50 * b : 0; o.flameW = 16 + 16 * b;
        o.legRot = 35 * c ((p - 0.72) / 0.15); o.smoke = c ((p - 0.78) / 0.22); o.glow = 0.8f * c ((p - 0.55) / 0.45); o.shake = p > 0.55f ? 1.2f + 1.5f * b : 2 * o.reGlow;
        o.status = p < 0.3f ? "DEORBIT BURN" : p < 0.55f ? "RE-ENTRY" : p < 0.75f ? "LANDING BURN" : "LEGS DEPLOYED"; o.zeroLabel = "ZERO \xc2\xb7 ON THE PAD";
        if (up) { o.rocketY = 0; o.scale = 1; o.flameH = 0; o.legRot = 35; o.shake = 0; o.reGlow = 0; o.smoke = std::max (0.35f, 1 - (float) z / 2.5f); o.glow = c (0.8 - z / 2); o.word = "TOUCHDOWN"; o.flash = 0.45f * c (1 - z / 1.4); o.dust = c (z / 1.2); o.status = "TOUCHDOWN"; }
    }
    return o;
}

// ---- the stages: how much of each the build has at a THRUST (0..1) (first shapes; the engine will refine them)
constexpr int kStages = 11;
// ROLL's step for THRUST x: off below 40 %, then 1/4, 1/8, 1/16 and 1/32 (from 85 %)
inline int rollStep (double x) { x = std::clamp (x, 0.0, 1.0); return x < 0.4 ? 0 : 1 + (int) std::floor ((x - 0.4) / 0.6 * 3.999); }
inline const char* stageName (int i) { static const char* n[] = { "FILTER", "ROLL", "PITCH", "SPACE", "WIDTH", "GRIT", "RISE", "DRY", "DIM", "PHASER", "FLANGER" }; return n[i]; }
// Each stage follows THRUST along a bend: 0 evenly, above 0 later (it holds back, then comes in), below 0 earlier.
// The defaults are each stage's own; FILTER's comes from the mission; Shift-drag in a lane bends it.
constexpr double kCurveMin = -6, kCurveMax = 6;
inline const char* curveParamOf (int i) { static const char* p[] = { "filterCurve", "rollCurve", "pitchCurve", "spaceCurve", "widthCurve", "gritCurve", "riseCurve", "dryCurve", "dimCurve", "phaserCurve", "flangerCurve" }; return p[i]; }
inline double defaultCurve (int i) { static const double d[] = { 2.5, 0, 0, -2.5, 0, 3, -0.6, 4, 4, 1, 1 }; return d[i]; }
inline double bend (double x, double k)
{
    x = std::clamp (x, 0.0, 1.0); k = std::clamp (k, kCurveMin, kCurveMax);
    return std::abs (k) < 1e-3 ? x : (std::exp (k * x) - 1) / (std::exp (k) - 1);
}
struct Shape                                       // the bends, and where the riser comes in (0..0.9)
{
    double k[11] = { 2.5, 0, 0, -2.5, 0, 3, -0.6, 4, 4, 1, 1 }; double riseStart = 0;
};
inline double stageCurve (int i, double x, const Shape& sh = {})
{
    x = std::clamp (x, 0.0, 1.0);
    switch (i)
    {
        case 1: return rollStep (bend (x, sh.k[1])) / 4.0;
        case 6: { const double s = std::clamp (sh.riseStart, 0.0, 0.9); return x <= s ? 0.0 : bend ((x - s) / (1 - s), sh.k[6]); }   // the riser from RISE START on
        default: return bend (x, sh.k[i]);
    }
}
// FILTER's high-pass for an amount v: 20 Hz up to 20 kHz at full (EXIT, with its low-pass too, up to about 3.5 kHz)
inline double filterHz (double v, bool exitMode = false) { return 20.0 * std::pow (1000.0, v * (exitMode ? 0.75 : 1.0)); }
constexpr double kDimDb = 24.0;         // DIM at full depth and full THRUST: the whole output, track and room together
constexpr double kDryFadeDb = 30.0;     // DRY at full depth and full THRUST
constexpr double kSend = 2.5;           // the space's send level (calibrated against the references)
constexpr double kEarly = 0.4;          // the immediate, smeared part of SPACE (before the tail)
constexpr double kWashThrow = 1.0;      // WASH: the space and the echo sent up to twice as hard over the last bar before the marker
constexpr double kWashEcho = 0.7;       // WASH: the echo's level from the throw on (dotted eighths unless the mission has its own)
constexpr double kWashTail = 7.0;       // WASH: the reverb's tail after the marker, in seconds
constexpr double kGuardRoom = 1.0;      // PEAK GUARD's target: the input's own peak level times this
constexpr double kShareAll = 0.5;       // PEAK GUARD lowers everything together by up to 6 dB before it touches the added sound alone
constexpr double kWetFloor = 0.125;     // PEAK GUARD turns the added sound down at most this far (-18 dB), smoothly; the rest comes off everything
// the stage's amount at THRUST x with its DEPTH (0..1; ROLL: the fastest repeat 0..4), as the engine uses it
inline double stageAmount (int i, double x, double depth, int rollMax = 4, const Shape& sh = {})
{
    if (i == 1) return std::min (rollMax, rollStep (bend (x, sh.k[1]))) / 4.0;
    return stageCurve (i, x, sh) * std::clamp (depth, i == 4 ? -1.0 : 0.0, 1.0);      // (WIDTH can go below 0: towards mono)
}
inline std::string stageText (int i, double x, double depth, int mode, int rollMax = 4, const Shape& sh = {})
{
    const double v = stageAmount (i, x, depth, rollMax, sh); char b[32];
    switch (i)
    {
        case 0: if (v < 1e-4) std::snprintf (b, sizeof (b), "OFF");
                else if (mode == Fall) std::snprintf (b, sizeof (b), "LP %dk", (int) std::lround (20 * std::pow (0.03, v)));
                else { const double hz = filterHz (v, mode == Exit); if (hz < 1000) std::snprintf (b, sizeof (b), "HP %d", (int) std::lround (hz)); else std::snprintf (b, sizeof (b), "HP %.1fk", hz / 1000); } break;
        case 1: { static const char* r[] = { "OFF", "1/4", "1/8", "1/16", "1/32" }; std::snprintf (b, sizeof (b), "%s", mode == Exit ? "OFF" : r[(int) std::lround (v * 4)]); break; }
        case 2: std::snprintf (b, sizeof (b), "%s%d", mode == Fall ? "-" : "+", (int) std::lround (60 * v)); break;
        case 3: std::snprintf (b, sizeof (b), "%d%%", (int) std::lround (100 * v)); break;
        case 4: if (v < -0.005) std::snprintf (b, sizeof (b), "MONO %d%%", (int) std::lround (-100 * v)); else std::snprintf (b, sizeof (b), "%d%%", (int) std::lround (100 + 50 * v)); break;
        case 5: std::snprintf (b, sizeof (b), "%d%%", (int) std::lround (100 * v)); break;
        case 6: if (v < 0.01) std::snprintf (b, sizeof (b), "OFF"); else std::snprintf (b, sizeof (b), "%ddB", (int) std::lround (-24 + 24 * v)); break;   // (the layer's level against the track)
        case 7: if (v < 0.005) std::snprintf (b, sizeof (b), "OFF"); else std::snprintf (b, sizeof (b), "%.1fdB", -kDryFadeDb * v); break;
        case 8: if (v < 0.005) std::snprintf (b, sizeof (b), "OFF"); else std::snprintf (b, sizeof (b), "%.1fdB", -kDimDb * v); break;
        default: if (v < 0.005) std::snprintf (b, sizeof (b), "OFF"); else std::snprintf (b, sizeof (b), "%d%%", (int) std::lround (100 * v)); break;
    }
    return b;
}
}
