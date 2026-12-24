#pragma once
// SHEAR: split distortion. The sound is cut into slices along one axis, each slice gets its own distortion.
//
//   input -> HEAT BAND (only the band is processed; the rest passes clean) -> [FILTER PRE]
//         -> SPLIT by BAND (crossovers) | TEXTURE (tone / noise / transients, spectral) | POLARITY (+ / -) | TIME (hit / body / tail)
//         -> per slice: [FILTER on this slice] -> drive -> TYPE -> auto level -> LEVEL, MIX  (types: 5 analog circuits
//            from FEVER, 10 shapes from KRUSH, 6 spectral modes from SHRAPNEL, or CLEAN)
//         -> sum -> [FILTER POST] -> RESONATE (tuned feedback, optionally through the filter)
//         -> TILT, DYNAMICS, LEVEL MATCH, OUTPUT -> MIX with the dry -> + the clean outside of the heat band -> clip
//
// MOVE modulates one control from the hits, the tempo or the loudness. Everything lines up: slices with
// different latencies (oversampling, spectral frames) are delayed to the slowest one, and the host is told.
#include <juce_dsp/juce_dsp.h>
#include "SpectralEngine.h"
#include "LinearSplit.h"
#include "LfoShapes.h"
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <memory>
#include <vector>
#include <cstdint>

namespace shr
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxSlices = 4;

enum Axis { Band = 0, Texture, Polarity, Time, MidSide, kAxes };
inline const char* axisName (int a) { static const char* n[] = { "BAND", "TEXTURE", "POLARITY", "TIME", "MID/SIDE" }; return n[juce::jlimit (0, kAxes - 1, a)]; }

// modulation sources: 4 LFOs, 2 envelope followers, 4 macros (one numbering for routes)
constexpr int kEnvs = 2, kMacros = 4, kSources = 4 + kEnvs + kMacros;
constexpr int kEnvFirst = 4, kMacroFirst = 4 + kEnvs;
inline bool isLfoSource (int s) { return s >= 0 && s < kEnvFirst; }
inline bool isEnvSource (int s) { return s >= kEnvFirst && s < kMacroFirst; }
inline bool isMacroSource (int s) { return s >= kMacroFirst && s < kSources; }

// ---------------------------------------------------------------- the types
// New types are added at the end, so saved projects and presets keep their types.
enum Type
{
    Clean = 0,
    Tape, Iron, Germ, Triode, Pentode,                                                   // ANALOG (FEVER)
    Tube, SoftClip, HardClip, Asym, Diode, Fold, Bits, Saturate, Overdrive, Krush,       // SHAPE (KRUSH)
    Harmonics, SpecClip, Crush, Smear, Scramble, Warp,                                   // SPECTRAL (SHRAPNEL)
    Rectify, Foldback, Cubic, Arctan, Sigmoid,                                           // SHAPE: CLIP & SATURATE
    GateFuzz, WallFuzz, OpAmp, Stacked,                                                  // SHAPE: FUZZ & GAIN
    TriFold, MultiFold, Chebyshev, Poly, SineDrive,                                      // SHAPE: FOLD & HARMONICS
    Bitwise, MuLaw, Overflow, Slew, Dropout,                                             // SHAPE: DIGITAL
    BiasDrift, Sag, ExpandFuzz,                                                          // SHAPE: DYNAMIC
    Transistor, Console, Cassette,                                                       // SHAPE: CHARACTER
    ModFM, ModAM, ModRM, ModPD,                                                          // MOD: a carrier moves the sound
    Draw,                                                                                // SHAPE: DRAW (your own curve)
    CycleBend, CycleSync,                                                                // SHAPE: CYCLE (each cycle of a pitched sound, reshaped)
    kTypes
};
enum Family { FamClean = 0, FamAnalog, FamShape, FamSpectral, FamMod };
inline int familyOf (int t) { return t == Clean ? FamClean : t <= Pentode ? FamAnalog : t <= Krush ? FamShape : t <= Warp ? FamSpectral : (t >= ModFM && t <= ModPD) ? FamMod : FamShape; }

// SHAPE's categories, and the types in each (in the order the list shows them)
enum ShapeGroup { GClip = 0, GFuzz, GFold, GDigital, GDynamic, GCharacter, GCycle, GDraw, kShapeGroups };
inline const char* shapeGroupName (int g) { static const char* n[] = { "CLIP & SATURATE", "FUZZ & GAIN", "FOLD & HARMONICS", "DIGITAL", "DYNAMIC", "CHARACTER", "CYCLE", "DRAW" }; return n[juce::jlimit (0, kShapeGroups - 1, g)]; }
inline bool isCycle (int t) { return t == CycleBend || t == CycleSync; }
inline const std::vector<int>& shapeGroupTypes (int g)
{
    static const std::vector<int> t[kShapeGroups] = {
        { Tube, SoftClip, HardClip, Asym, Diode, Saturate, Overdrive, Rectify, Foldback, Cubic, Arctan, Sigmoid },
        { GateFuzz, WallFuzz, OpAmp, Stacked, Krush },
        { Fold, TriFold, MultiFold, Chebyshev, Poly, SineDrive },
        { Bits, Bitwise, MuLaw, Overflow, Slew, Dropout },
        { BiasDrift, Sag, ExpandFuzz },
        { Transistor, Console, Cassette },
        { CycleBend, CycleSync },
        { Draw } };
    return t[juce::jlimit (0, kShapeGroups - 1, g)];
}
inline int shapeGroupOf (int type)
{
    for (int g = 0; g < kShapeGroups; ++g) for (int t : shapeGroupTypes (g)) if (t == type) return g;
    return -1;
}
inline const char* typeName (int t)
{
    static const char* n[kTypes] = { "CLEAN", "TAPE", "IRON", "GERM", "TRIODE", "PENTODE",
                                     "TUBE", "SOFT CLIP", "HARD CLIP", "ASYM", "DIODE", "FOLD", "BITS", "SATURATE", "OVERDRIVE", "KRUSH",
                                     "HARMONICS", "CLIP", "CRUSH", "SMEAR", "SCRAMBLE", "WARP",
                                     "RECTIFY", "FOLDBACK", "CUBIC", "ARCTAN", "SIGMOID",
                                     "GATE FUZZ", "WALL FUZZ", "OP-AMP", "STACKED",
                                     "TRI FOLD", "MULTI FOLD", "CHEBYSHEV", "POLY", "SINE DRIVE",
                                     "BITWISE", "MU-LAW", "OVERFLOW", "SLEW", "DROPOUT",
                                     "BIAS DRIFT", "SAG", "EXPAND FUZZ",
                                     "TRANSISTOR", "CONSOLE", "CASSETTE",
                                     "FM", "AM", "RM", "PD", "DRAW", "BEND", "SYNC" };
    return n[juce::jlimit (0, kTypes - 1, t)];
}
inline const char* familyName (int f) { static const char* n[] = { "UNTOUCHED", "ANALOG", "SHAPE", "SPECTRAL", "MOD" }; return n[juce::jlimit (0, 4, f)]; }
// what CHARACTER does, per type
inline const char* characterName (int t)
{
    static const char* n[kTypes] = { "\xe2\x80\x94", "COLOUR", "COLOUR", "COLOUR", "COLOUR", "COLOUR",
                                     "WARMTH", "KNEE", "FOLDBACK", "ASYMMETRY", "THRESHOLD", "FOLDS", "BITS", "SOFTNESS", "GRIT", "GNARL",
                                     "EVEN\xc2\xb7ODD", "WIDTH", "BLOCKS", "BLUR", "GATING", "STRETCH",
                                     "HALF\xc2\xb7" "FULL", "THRESHOLD", "KNEE", "CURVE", "SLOPE",
                                     "STARVE", "SCOOP", "SLEW", "GAIN SPLIT",
                                     "FOLDS", "STAGES", "HARMONIC", "EVEN\xc2\xb7ODD", "CHAOS",
                                     "PATTERN", "BITS", "WRAP", "RATE", "AMOUNT",
                                     "DRIFT", "RECOVERY", "THRESHOLD",
                                     "BUZZ", "WEIGHT", "WEAR",
                                     "RATIO", "RATIO", "RATIO", "RATIO", "MIRROR", "\xe2\x88\x92 \xc2\xb7 \xc2\xb1 \xc2\xb7 +", "WINDOW" };
    return n[juce::jlimit (0, kTypes - 1, t)];
}
// types with memory (envelopes, filters, held samples): run sample by sample in the slice, drawn from their static shape
inline bool hasState (int t) { return t == GateFuzz || t == WallFuzz || t == OpAmp || t == Slew || t == Dropout || t == BiasDrift || t == Sag || t == ExpandFuzz || t == Cassette; }

// ---- static curves (also used to draw the scope)
namespace curves
{
inline float analog (int t, float x, float bias = 0.3f)
{
    switch (t)
    {
        case Tape:    return std::tanh (x + 0.04f) - std::tanh (0.04f);
        case Iron:    return x / std::sqrt (1.0f + x * x);
        case Germ:    return x >= 0.0f ? (1.0f - std::exp (-1.15f * x)) / 1.15f : -(1.0f - std::exp (0.85f * x)) / 0.85f;
        case Triode:  { const float t0 = std::tanh (bias); return (std::tanh (x + bias) - t0) / (1.0f - t0 * t0); }
        case Pentode: { const float a = std::abs (x); return x / std::sqrt (std::sqrt (1.0f + a * a * a * a)); }
        default:      return x;
    }
}
inline float shape (int t, float x, float s)   // KRUSH's curves; s = CHARACTER 0..1
{
    const float ax = std::abs (x), sg = x < 0.0f ? -1.0f : 1.0f;
    switch (t)
    {
        case Tube: { const float a = 1.0f + 3.0f * s; return x >= 0.0f ? 1.0f - std::exp (-x) : -(1.0f - std::exp (a * x)) / a; }
        case SoftClip: { const float p = 1.5f + 8.5f * s; return x / std::pow (1.0f + std::pow (ax, p), 1.0f / p); }
        case HardClip:
        {
            if (ax <= 1.0f) return x;
            const float z = std::fmod (s * (ax - 1.0f), 4.0f);
            return sg * (1.0f - (2.0f - std::abs (z - 2.0f)));
        }
        case Asym: { const float fl = 1.0f - 0.7f * s; return x >= 0.0f ? std::min (x, 1.0f) : -fl * std::tanh (-x / fl); }
        case Diode: { const float v = 1.0f - 0.75f * s; return x >= 0.0f ? v * (1.0f - std::exp (-x / v)) : -std::tanh (-x); }
        case Fold: return std::sin (1.5707963f * (1.0f + 3.0f * s) * x);
        case Saturate: { const float th = std::tanh (x); return th + s * (x / (1.0f + ax) - th); }
        case Overdrive:
        {
            const float n = 3.0f + 6.0f * s, c = n / (n - 1.0f), u = ax / c;
            return u >= 1.0f ? sg : sg * c * (u - std::pow (u, n) / n);
        }
        case Krush:
        {
            const float th = std::tanh (x);
            const float body = (std::tanh (1.6f * x) + 0.2f * th * th) / 1.2f;
            const float fold = std::sin (1.5707963f * body * (1.6f + 1.6f * s));
            const float snarl = 0.7f * fold + 0.3f * (2.0f * std::abs (fold) - 1.0f);
            const float m = 0.35f + 0.4f * s;
            return (1.0f - m) * body + m * snarl;
        }
        case Bits: { const float q = std::exp2 (16.0f - 12.0f * s - 1.0f); return std::round (juce::jlimit (-1.0f, 1.0f, x) * q) / q; }

        // ---- CLIP & SATURATE
        case Rectify: return std::tanh ((1.0f - s) * std::max (x, 0.0f) + s * ax);                  // half wave .. full wave (an octave up)
        case Foldback:
        {
            const float th = 1.0f - 0.75f * s;                                                        // over the threshold it mirrors back down
            if (ax <= th) return x / th;
            return sg * (std::abs (std::abs (std::fmod (ax - th, th * 4.0f)) - th * 2.0f) - th) / th;
        }
        case Cubic: { const float u = juce::jlimit (-1.0f, 1.0f, x * (0.6f + 0.8f * s)); return 1.5f * (u - u * u * u / 3.0f); }
        case Arctan: return std::atan (x * (0.5f + 2.5f * s)) * 0.63661977f;
        case Sigmoid: { const float a = 2.0f + 30.0f * s * s; return 2.0f / (1.0f + std::exp (-a * x)) - 1.0f; }

        // ---- FUZZ & GAIN (the gated and filtered ones run with memory in the slice; these are their still shapes)
        case GateFuzz: return x >= 0.0f ? std::tanh (2.5f * x) : -0.7f * std::tanh (-1.2f * x);
        case WallFuzz: { const float a = std::tanh (3.0f * x); return std::tanh (3.0f * a); }
        case OpAmp: return juce::jlimit (-0.9f, 1.0f, 1.6f * x + 0.05f);
        case Stacked: { const float a = 1.0f + 5.0f * s, b = 1.0f + 5.0f * (1.0f - s); return std::tanh (std::tanh (a * x) * b) / std::tanh (b); }

        // ---- FOLD & HARMONICS
        case TriFold: return 0.63661977f * std::asin (std::sin (1.5707963f * x * (1.0f + 3.0f * s)));   // straight-line folds
        case MultiFold:
        {
            const float st = 1.0f + 3.0f * s; const int whole = (int) st; const float fr = st - (float) whole;
            float u = x, prev = x;
            for (int k = 0; k < whole + 1; ++k) { prev = u; u = std::sin (1.5707963f * 1.3f * u); }
            return whole >= 4 ? prev : prev + fr * (u - prev);
        }
        case Chebyshev:
        {
            const int h = 2 + (int) std::lround (s * 6.0f);                                            // adds exactly one harmonic, 2nd .. 8th
            const float u = std::tanh (x);
            return 0.5f * u + 0.5f * std::cos ((float) h * std::acos (juce::jlimit (-1.0f, 1.0f, u)));
        }
        case Poly: { const float u = std::tanh (x); return (1.0f - s) * (u + 0.6f * u * u) / 1.6f + s * 1.5f * (u - u * u * u / 3.0f); }
        case SineDrive: return std::sin (3.14159265f * x * (1.0f + s) + s * std::sin (7.0f * x));

        // ---- DIGITAL
        case Bitwise:
        {
            const int q = (int) (juce::jlimit (-1.0f, 1.0f, x) * 32767.0f), sh = 1 + (int) std::lround (s * 7.0f);
            return (float) (q ^ (q >> sh)) / 32767.0f;                                                   // silence stays silent
        }
        case MuLaw:
        {
            const float mu = 255.0f, c = sg * std::log1p (mu * std::min (ax, 1.0f)) / std::log1p (mu);
            const float steps = std::exp2 (7.0f - 4.0f * s);                                            // 8 bits .. 4 bits
            const float cq = std::round (c * steps) / steps;
            return (cq < 0 ? -1.0f : 1.0f) * std::expm1 (std::abs (cq) * std::log1p (mu)) / mu;
        }
        case Overflow: { const float th = 1.0f - 0.5f * s; float u = std::fmod (x + th, 2.0f * th); if (u < 0) u += 2.0f * th; return (u - th) / th; }
        case Slew: return std::tanh (x);
        case Dropout: return std::tanh (x);

        // ---- DYNAMIC (still shapes; the slice moves them with the sound)
        case BiasDrift: return std::tanh (x + 0.3f * s) - std::tanh (0.3f * s);
        case Sag: return std::tanh (x);
        case ExpandFuzz: return std::tanh (4.0f * x);

        // ---- CHARACTER
        case Transistor:
        {
            const float dz = 0.06f * s, u = sg * std::max (ax - dz, 0.0f) / (1.0f - dz);                // a little dead zone: the buzz
            return u >= 0.0f ? u / std::pow (1.0f + std::pow (u, 8.0f), 0.125f) : u / std::pow (1.0f + std::pow (-u / 0.8f, 6.0f), 1.0f / 6.0f);
        }
        case Console: { const float w = 0.05f + 0.2f * s; return std::tanh (0.9f * x + w * x * x) / 0.9f; }
        case Cassette: return std::tanh (1.2f * x) / 1.2f + 0.05f * s * std::tanh (x) * std::tanh (x);
        default: return x;
    }
}
// one type's static transfer (drive in dB, character 0..1, bias -1..1), for the scope; spectral types draw as their input
inline float transfer (int t, float x, float driveDb, float ch, float bias)
{
    const float g = juce::Decibels::decibelsToGain (driveDb);
    const int f = familyOf (t);
    if (f == FamAnalog)
    {
        const float b = 0.5f * bias;
        return (analog (t, x * g + b) - analog (t, b)) / std::min (g, 1.0f);
    }
    if (f == FamShape)
    {
        if (t == Bits) return shape (Bits, x, ch);
        const float b = 0.5f * bias;
        return shape (t, x * g + b, ch) - shape (t, b, ch);
    }
    return x;
}
}

// ---------------------------------------------------------------- small filters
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
    void shelf (bool high, double fs, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
        if (high) setCoefs (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                            (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        else      setCoefs (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                            (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void bell (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * std::max (0.1, q));
        setCoefs (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
};
struct LR4
{
    Biquad a, b;
    void lowpass (double fs, double f) { a.lowpass (fs, f); b.lowpass (fs, f); }
    void highpass (double fs, double f) { a.highpass (fs, f); b.highpass (fs, f); }
    void reset() { a.reset(); b.reset(); }
    inline double process (double x) { return b.process (a.process (x)); }
};
struct AllpassLR4 { LR4 lp, hp; void set (double fs, double f) { lp.lowpass (fs, f); hp.highpass (fs, f); } void reset() { lp.reset(); hp.reset(); } inline double process (double x) { return lp.process (x) + hp.process (x); } };

// state-variable filter (TPT): low, band and high outputs at once
struct SVF
{
    double g = 0, k = 1.4, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double fs, double f, double q) { g = std::tan (kPi * juce::jlimit (10.0, fs * 0.45, f) / fs); k = 1.0 / std::max (0.3, q); a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    // without the Q floor (the DIFFUSER's all-passes go down to Q 0.03: two real poles, a very wide smear)
    void setWide (double fs, double f, double q) { g = std::tan (kPi * juce::jlimit (5.0, fs * 0.45, f) / fs); k = 1.0 / std::max (0.01, q); a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void reset() { ic1 = ic2 = 0; }
    inline void process (double x, double& lp, double& bp, double& hp)
    {
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

// a delay with a fixed (integer) length that can be changed (it clears when it does)
struct Delay
{
    std::vector<float> buf; int len = 0, pos = 0;
    void prepare (int maxLen) { buf.assign ((size_t) std::max (1, maxLen + 1), 0.0f); pos = 0; }
    void setLength (int l) { l = juce::jlimit (0, (int) buf.size() - 1, l); if (l != len) { len = l; std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; } }
    inline float process (float x)
    {
        if (len == 0) return x;
        const float y = buf[(size_t) pos]; buf[(size_t) pos] = x;
        if (++pos >= len) pos = 0;
        return y;
    }
};

// ---------------------------------------------------------------- settings
struct SliceSettings
{
    int type = Clean;
    float driveDb = 12.0f;        // 0..36
    float character = 0.5f;       // 0..1
    float bias = 0.0f;            // -1..1
    float mix = 1.0f;             // 0..1
    float levelDb = 0.0f;         // -24..+12
    bool solo = false, mute = false;
};
// new filters are added at the end, so saved projects keep theirs; filterOrder() is the order the list shows
enum FilterType { FVowel = 0, FClassic, FNotchPeak, FComb, FPhaser, FScream, FLadder, FFlanger, FReverb, FDiffuser, FRing, FShear, FReject, kFilterTypes };
inline const char* filterName (int f)
{
    static const char* n[] = { "VOWEL", "CLASSIC", "NOTCH \xe2\x80\xba PEAK", "COMB", "PHASER", "SCREAM", "LADDER", "FLANGER", "REVERB", "DIFFUSER", "RING", "SHEAR", "REJECT" };
    return n[juce::jlimit (0, kFilterTypes - 1, f)];
}
// DIFFUSER's knobs, as Serum 2's Diffusor maps them (measured from renders)
inline int diffuserStages (double morph) { return 1 + (int) std::floor (63.0 * juce::jlimit (0.0, 1.0, morph) + 1.0e-6); }
inline double diffuserQ (double res) { const double k = juce::jlimit (0.0, 1.0, res); return std::exp (0.4746 * k * k + 5.7819 * k - 3.3577); }
inline const char* filterMorphText (int f)
{
    static const char* n[] = { "A \xc2\xb7 E \xc2\xb7 I \xc2\xb7 O \xc2\xb7 U", "LP \xe2\x80\xba BP \xe2\x80\xba HP", "NOTCH \xe2\x80\xba PEAK", "\xe2\x88\x92 \xe2\x80\xba +", "STAGES",
                               "SOFT \xe2\x80\xba SCREAM", "12 \xe2\x80\xba 24 dB", "STILL \xe2\x80\xba SWEEP", "DARK \xe2\x80\xba BRIGHT", "STAGES", "SINE \xe2\x80\xba SQUARE", "SPLIT", "NARROW \xe2\x80\xba WIDE" };
    return n[juce::jlimit (0, kFilterTypes - 1, f)];
}
inline const std::vector<int>& filterOrder()
{
    static const std::vector<int> o { FClassic, FLadder, FNotchPeak, FReject, FVowel, FScream, FShear, FComb, FPhaser, FFlanger, FDiffuser, FReverb, FRing };
    return o;
}
inline const char* filterGroup (int f)
{
    switch (f) { case FClassic: case FLadder: case FNotchPeak: case FReject: return "CLASSIC"; case FVowel: case FScream: case FShear: return "CHARACTER"; default: return "TONAL"; }
}
enum PitchMode { AutoKey = 0, MidiNote, FreeHz };
inline double rejectPeakDb (double res) { return 24.0 * std::pow (std::max (0.0, res), 0.7); }   // REJECT: the bells on its edges
// ---- the MOD carrier: one wave, shared by every MOD slice (each slice plays it at its own RATIO)
enum CarrierSource { CarTrack = 0, CarMidi, CarKey, CarFree, CarSide };
enum CarrierShape { CarSine = 0, CarTri, CarSaw, CarSquare };
inline float modRatio (float character)
{
    static const float r[] = { 0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };
    return r[juce::jlimit (0, 8, (int) std::lround (character * 8.0f))];
}
inline juce::String modRatioText (float character)
{
    const float r = modRatio (character);
    return juce::String::fromUTF8 ("\xc3\x97") + (r == 0.25f ? juce::String ("1/4") : r == 0.5f ? juce::String ("1/2") : r == 1.5f ? juce::String ("1.5") : juce::String ((int) r));
}
// the most a MOD FM or PD slice moves the sound in time: their fixed latency
constexpr double kModMaxDelaySec = 0.008;

// ---- pitch of a single note (YIN, on a copy at about 12 kHz): for the carrier's TRACK and SIDECHAIN pitch
class PitchTracker
{
public:
    void prepare (double rate)
    {
        decim = std::max (1, (int) std::lround (rate / 12000.0)); r = rate / decim;
        maxLag = (int) (r / 30.0); minLag = std::max (2, (int) (r / 1200.0)); win = maxLag;
        ring.assign ((size_t) (win + maxLag + 8), 0.0f); d.assign ((size_t) maxLag + 2, 0.0f);
        pos = 0; acc = 0; accN = 0; hc = 0; hop = std::max (64, (int) (r * 0.02)); hz = 55.0; level = 0;
    }
    inline void push (float x)
    {
        acc += x; if (++accN < decim) return;
        const float v = acc / (float) accN; acc = 0; accN = 0;
        ring[(size_t) pos] = v; pos = (pos + 1) % (int) ring.size();
        level = std::max (std::abs (v), level * 0.9995f);
        if (++hc >= hop) { hc = 0; analyse(); }
    }
    double hz = 55.0;          // the last pitch heard (held while there is none)
    bool voiced = false;
private:
    void analyse()
    {
        if (level < 0.003f) { voiced = false; return; }
        const int N = (int) ring.size();
        auto at = [&] (int k) { return ring[(size_t) ((pos - (win + maxLag) + k + 2 * N) % N)]; };
        // difference function, normalised by its running mean (YIN); then the first dip under the threshold
        double run = 0; d[0] = 1;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double sum = 0;
            for (int j = 0; j < win; ++j) { const float df = at (j) - at (j + tau); sum += df * df; }
            run += sum;
            d[(size_t) tau] = (float) (run > 0 ? sum * tau / run : 1.0);
        }
        int best = -1;
        for (int tau = minLag; tau < maxLag; ++tau)
            if (d[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < maxLag && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) { voiced = false; return; }
        // parabolic interpolation around the dip
        double t = best;
        if (best > 1 && best < maxLag)
        {
            const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1], den = a - 2 * b + c;
            if (std::abs (den) > 1e-9) t = best + 0.5 * (a - c) / den;
        }
        const double f = r / t;
        // glide in the log domain, jump on a new note
        const double ratio = f / hz;
        hz = (ratio > 1.06 || ratio < 0.94) ? f : hz * std::pow (ratio, 0.5);
        voiced = true;
    }
    int decim = 4, maxLag = 400, minLag = 10, win = 400, pos = 0, accN = 0, hc = 0, hop = 240; double r = 12000; float acc = 0, level = 0;
    std::vector<float> ring, d;
};

// the LFOs' own settings (their shapes and where they go come with the ModState)
// oversampling choices: 2x, 4x, 8x (linear phase), LOW LATENCY (2x, IIR: a few samples)
constexpr int kOsChoices = 4, kOsLow = 3;
inline int osFactor (int idx) { return idx == kOsLow ? 2 : 1 << (juce::jlimit (0, 2, idx) + 1); }

struct LfoSettings
{
    bool hz = false;            // false: synced to beats (div), true: free in Hz
    int div = 8;                // index into lfo::divisions()
    float rateHz = 1.0f;
    int trig = lfo::TrSync;
    float phase = 0.0f;         // 0..1
    float smoothMs = 0.0f;
    bool bipolar = false;
};

struct Settings
{
    int axis = Band, numSlices = 3;
    float crossover[kMaxSlices - 1] = { 120.0f, 900.0f, 4000.0f };   // BAND
    float cutMs[2] = { 14.0f, 90.0f };                                // TIME: hit ends, body ends
    float polBias = 0.0f;                                             // POLARITY: where the halves meet (-1..1)
    std::array<SliceSettings, kMaxSlices> slice;
    // FILTER
    bool filterOn = true;
    int filterType = FVowel, filterOnSlice = 0;          // 0 = ALL, 1..4 = that slice
    bool filterPost = true, cutoffKey = false;
    float cutoffHz = 800.0f, morph = 0.3f, spreadSt = 0.0f, res = 0.4f, filterDriveDb = 0.0f, filterMix = 0.0f;
    // RESONATE
    float feedback = 0.0f, decayMs = 400.0f, resTone = 0.0f, resPitch = 0.5f;
    int pitchMode = AutoKey; bool throughFilter = true;
    int keyTonic = -1; bool keyMinor = true;            // the key in use (detected or chosen); -1 = none yet
    int midiNote = -1;
    // MOVE
    std::array<LfoSettings, lfo::kLfos> lfo;
    // MOD carrier
    int carSource = CarTrack, carShape = CarSine; float carOct = 0.0f, carSemi = 0.0f, carFine = 0.0f, carHz = 110.0f; bool carSideAudio = false;
    // MOD on the whole sound: 0 off, else ModFM.. ModPD; before the split (PRE) or after the slices (POST)
    int wholeType = 0; float wholeDepth = 0.5f, wholeRatio = 0.25f; bool wholePost = false;
    struct EnvSettings { bool side = false; float attMs = 5.0f, relMs = 120.0f, gainDb = 0.0f; };
    std::array<EnvSettings, kEnvs> env;
    std::array<float, kMacros> macro {};      // 0..1
    int midiNotes = 0;          // counts note-ons: a change retriggers the LFOs in RETRIG and ONE SHOT
    double bpm = 120.0, ppq = 0.0; bool playing = false, havePpq = false;
    // OUTPUT
    float heatLo = 20.0f, heatHi = 20000.0f, tilt = 0.0f, dynamics = 0.0f, mix = 1.0f, outDb = 0.0f;
    float glue = 0.0f;          // 0..1: the bus compressor on the wet (BUS), or how deep OTT goes
    int glueMode = 0;           // 0 BUS, 1 OTT
    // EQ: low shelf, two bells, high shelf; PRE (into the distortion, the dry untouched) or POST (on the wet, before GLUE)
    bool eqOn = false, eqPost = false;
    std::array<float, 4> eqF { 80.0f, 400.0f, 2500.0f, 8000.0f }, eqG {}, eqQ { 0.7f, 1.0f, 1.0f, 0.7f };
    bool levelMatch = true, clip = true, delta = false;
    bool linear = false;            // BAND: the crossovers in linear phase (no phase turn; about 53 ms of latency)
    int os = 0;                                          // 0: 2x, 1: 4x, 2: 8x
};

// settings that depend on each other (after modulation too)
inline void sanitize (Settings& s)
{
    for (int k = 1; k < 3; ++k) s.crossover[k] = std::max (s.crossover[k], s.crossover[k - 1] * 1.15f);
    s.cutMs[1] = std::max (s.cutMs[1], s.cutMs[0] + 4.0f);
    s.heatHi = std::max (s.heatHi, s.heatLo * 1.2f);
}

// ---------------------------------------------------------------- modulation: which LFOs move which control, by how much
// A target is one parameter: its range (to turn 0..1 back into its value), where its knob sits (base, 0..1, set each block),
// and up to one route from each LFO. The setter writes the moved value into the engine's settings.
using Setter = void (*) (Settings&, float);
struct ModTarget
{
    Setter set = nullptr;
    const juce::NormalisableRange<float>* range = nullptr;
    float base = 0.0f;
    int n = 0;
    std::array<int, kSources> lfo {};          // the source (LFO, ENV or MACRO)
    std::array<float, kSources> depth {};
};
struct ModState
{
    std::array<lfo::Shape, lfo::kLfos> shapes;
    static constexpr int kCurve = 1024;
    std::array<std::array<float, kCurve + 1>, 4> curves {};   // DRAW: each slice's curve, input -1..1 over the table, output -1..1
    static constexpr int kMaxTargets = 64;
    std::array<ModTarget, kMaxTargets> targets;
    int numTargets = 0;
};

// every control an LFO can move, with how its value goes into the settings
inline Setter setterFor (const juce::String& id)
{
    struct E { const char* id; Setter s; };
    static const E table[] = {
        { "xo1", [] (Settings& s, float v) { s.crossover[0] = v; } }, { "xo2", [] (Settings& s, float v) { s.crossover[1] = v; } },
        { "xo3", [] (Settings& s, float v) { s.crossover[2] = v; } }, { "cutHit", [] (Settings& s, float v) { s.cutMs[0] = v; } },
        { "cutBody", [] (Settings& s, float v) { s.cutMs[1] = v; } }, { "polBias", [] (Settings& s, float v) { s.polBias = v * 0.01f; } },
#define SHR_SLICE(N) \
        { "drive" #N, [] (Settings& s, float v) { s.slice[N - 1].driveDb = v; } }, \
        { "char" #N, [] (Settings& s, float v) { s.slice[N - 1].character = v * 0.01f; } }, \
        { "bias" #N, [] (Settings& s, float v) { s.slice[N - 1].bias = v * 0.01f; } }, \
        { "smix" #N, [] (Settings& s, float v) { s.slice[N - 1].mix = v * 0.01f; } }, \
        { "level" #N, [] (Settings& s, float v) { s.slice[N - 1].levelDb = v; } },
        SHR_SLICE (1) SHR_SLICE (2) SHR_SLICE (3) SHR_SLICE (4)
#undef SHR_SLICE
        { "cutoff", [] (Settings& s, float v) { s.cutoffHz = v; } }, { "morph", [] (Settings& s, float v) { s.morph = v * 0.01f; } },
        { "spread", [] (Settings& s, float v) { s.spreadSt = v; } }, { "res", [] (Settings& s, float v) { s.res = v * 0.01f; } },
        { "fDrive", [] (Settings& s, float v) { s.filterDriveDb = v; } }, { "fMix", [] (Settings& s, float v) { s.filterMix = v * 0.01f; } },
        { "fb", [] (Settings& s, float v) { s.feedback = v * 0.01f; } }, { "decay", [] (Settings& s, float v) { s.decayMs = v; } },
        { "rTone", [] (Settings& s, float v) { s.resTone = v * 0.01f; } }, { "rPitch", [] (Settings& s, float v) { s.resPitch = v; } },
        { "heatLo", [] (Settings& s, float v) { s.heatLo = v; } }, { "heatHi", [] (Settings& s, float v) { s.heatHi = v; } },
        { "glue", [] (Settings& s, float v) { s.glue = v * 0.01f; } },
        { "eqLoF", [] (Settings& s, float v) { s.eqF[0] = v; } }, { "eqLoG", [] (Settings& s, float v) { s.eqG[0] = v; } },
        { "eqB1F", [] (Settings& s, float v) { s.eqF[1] = v; } }, { "eqB1G", [] (Settings& s, float v) { s.eqG[1] = v; } }, { "eqB1Q", [] (Settings& s, float v) { s.eqQ[1] = v; } },
        { "eqB2F", [] (Settings& s, float v) { s.eqF[2] = v; } }, { "eqB2G", [] (Settings& s, float v) { s.eqG[2] = v; } }, { "eqB2Q", [] (Settings& s, float v) { s.eqQ[2] = v; } },
        { "eqHiF", [] (Settings& s, float v) { s.eqF[3] = v; } }, { "eqHiG", [] (Settings& s, float v) { s.eqG[3] = v; } },
        { "tilt", [] (Settings& s, float v) { s.tilt = v * 0.01f; } }, { "dyn", [] (Settings& s, float v) { s.dynamics = v * 0.01f; } },
        { "mix", [] (Settings& s, float v) { s.mix = v * 0.01f; } }, { "out", [] (Settings& s, float v) { s.outDb = v; } },
        { "carOct", [] (Settings& s, float v) { s.carOct = v; } }, { "carSemi", [] (Settings& s, float v) { s.carSemi = v; } }, { "carFine", [] (Settings& s, float v) { s.carFine = v; } },
        { "carHz", [] (Settings& s, float v) { s.carHz = v; } },
        { "wmDepth", [] (Settings& s, float v) { s.wholeDepth = v * 0.01f; } }, { "wmRatio", [] (Settings& s, float v) { s.wholeRatio = v * 0.01f; } },
    };
    for (auto& e : table) if (id == e.id) return e.s;
    return nullptr;
}

// ---------------------------------------------------------------- key helpers
inline bool inScale (int pc, int tonic, bool minor)
{
    static const int mj[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, mn[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    if (tonic < 0) return true;
    const int d = ((pc - tonic) % 12 + 12) % 12;
    return (minor ? mn : mj)[d] != 0;
}
// the frequency of the nearest note of the key (any note if no key)
inline double snapToKey (double hz, int tonic, bool minor)
{
    const double m = 69.0 + 12.0 * std::log2 (std::max (10.0, hz) / 440.0);
    int best = (int) std::lround (m); double bd = 1e9;
    for (int k = (int) std::floor (m) - 3; k <= (int) std::ceil (m) + 3; ++k)
        if (inScale (k % 12, tonic, minor) && std::abs (k - m) < bd) { bd = std::abs (k - m); best = k; }
    return 440.0 * std::pow (2.0, (best - 69) / 12.0);
}
inline juce::String noteName (int midi)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
}

// ---------------------------------------------------------------- EQ: low shelf, two bells, high shelf (stereo)
struct Eq4
{
    std::array<std::array<Biquad, 4>, 2> bq;
    std::array<float, 4> f { -1, -1, -1, -1 }, g {}, q {};
    std::array<bool, 4> on {};
    void reset() { for (auto& c : bq) for (auto& b : c) b.reset(); }
    // coefficients only when something moved; a band at 0 dB is skipped
    void set (double fs, const std::array<float, 4>& F, const std::array<float, 4>& G, const std::array<float, 4>& Q)
    {
        for (int k = 0; k < 4; ++k)
        {
            if (F[(size_t) k] == f[(size_t) k] && G[(size_t) k] == g[(size_t) k] && Q[(size_t) k] == q[(size_t) k]) continue;
            f[(size_t) k] = F[(size_t) k]; g[(size_t) k] = G[(size_t) k]; q[(size_t) k] = Q[(size_t) k];
            const bool wasOn = on[(size_t) k];
            on[(size_t) k] = std::abs (G[(size_t) k]) > 0.01f;
            const double hz = juce::jlimit (20.0, fs * 0.45, (double) F[(size_t) k]);
            for (auto& c : bq)
            {
                if (! wasOn) c[(size_t) k].reset();
                if (k == 0) c[0].shelf (false, fs, hz, G[0]);
                else if (k == 3) c[3].shelf (true, fs, hz, G[3]);
                else c[(size_t) k].bell (fs, hz, Q[(size_t) k], G[(size_t) k]);
            }
        }
    }
    inline float process (int c, float x)
    {
        double y = x;
        for (int k = 0; k < 4; ++k) if (on[(size_t) k]) y = bq[(size_t) c][(size_t) k].process (y);
        return (float) y;
    }
    // the curve, in dB at hz (for the display)
    static double responseDb (double fs, const std::array<float, 4>& F, const std::array<float, 4>& G, const std::array<float, 4>& Q, double hz)
    {
        double db = 0;
        for (int k = 0; k < 4; ++k)
        {
            if (std::abs (G[(size_t) k]) <= 0.01f) continue;
            Biquad b; const double fk = juce::jlimit (20.0, fs * 0.45, (double) F[(size_t) k]);
            if (k == 0) b.shelf (false, fs, fk, G[0]); else if (k == 3) b.shelf (true, fs, fk, G[3]); else b.bell (fs, fk, Q[(size_t) k], G[(size_t) k]);
            const std::complex<double> z = std::polar (1.0, -2.0 * kPi * hz / fs), z2 = z * z;
            db += 20.0 * std::log10 (std::abs ((b.b0 + b.b1 * z + b.b2 * z2) / (1.0 + b.a1 * z + b.a2 * z2)) + 1e-12);
        }
        return db;
    }
};

// ---------------------------------------------------------------- GLUE in OTT mode: three bands, each squeezed from both sides
// The bands split at 88 Hz and 2.5 kHz (24 dB/oct, summing flat). In each, loud parts are pulled down (4:1 above
// -24 dBFS) and quiet parts pulled up (3:1 below -36 dBFS, at most +24 dB, fading out below -66 dBFS so silence and
// hiss stay where they are). Attack and release per band as in the classic preset. DEPTH (the GLUE knob) blends each
// band's gain towards 1, like OTT's own depth, which stays phase-true because every band keeps its own path.
struct OttGlue
{
    struct Band { double env = -120; double att = 0.9, rel = 0.99; };
    std::array<Band, 3> b;
    std::array<LR4, 2> lp1, hp1, lp2, hp2; std::array<AllpassLR4, 2> apLow;
    float maxDown = 0, maxUp = 0;           // this block's largest cut and boost (dB, for the meter)
    void prepare (double fs)
    {
        static const double att[3] = { 0.0478, 0.0224, 0.0135 }, rel[3] = { 0.282, 0.282, 0.132 };
        for (int k = 0; k < 3; ++k) { b[(size_t) k].att = std::exp (-1.0 / (att[k] * fs)); b[(size_t) k].rel = std::exp (-1.0 / (rel[k] * fs)); }
        for (int c = 0; c < 2; ++c)
        {
            lp1[(size_t) c].lowpass (fs, 88.0); hp1[(size_t) c].highpass (fs, 88.0);
            lp2[(size_t) c].lowpass (fs, std::min (2500.0, fs * 0.4)); hp2[(size_t) c].highpass (fs, std::min (2500.0, fs * 0.4));
            apLow[(size_t) c].set (fs, std::min (2500.0, fs * 0.4));
        }
        reset();
    }
    void reset()
    {
        for (auto& x : b) x.env = -120;
        for (int c = 0; c < 2; ++c) { lp1[(size_t) c].reset(); hp1[(size_t) c].reset(); lp2[(size_t) c].reset(); hp2[(size_t) c].reset(); apLow[(size_t) c].reset(); }
        maxDown = maxUp = 0;
    }
    static float gainDb (double env)
    {
        const double thrDown = -24.0, thrUp = -36.0;
        double g = 0;
        if (env > thrDown) g = -(env - thrDown) * (1.0 - 1.0 / 4.0);
        else if (env < thrUp)
        {
            g = std::min (24.0, (thrUp - env) * (1.0 - 1.0 / 3.0));
            g *= juce::jlimit (0.0, 1.0, (env + 78.0) / 12.0);            // no lift for silence: fades out from -66 to -78 dBFS
        }
        return (float) (g + 4.5);                                          // made up: -18 dBFS comes out at -18 dBFS
    }
    // both sides at once, in place; depth 0..1
    inline void process (float& L, float& R, float depth)
    {
        double band[3][2];
        const float in[2] = { L, R };
        for (int c = 0; c < 2; ++c)
        {
            const double x = in[c];
            const double lo = apLow[(size_t) c].process (lp1[(size_t) c].process (x)), rest = hp1[(size_t) c].process (x);
            band[0][c] = lo; band[1][c] = lp2[(size_t) c].process (rest); band[2][c] = hp2[(size_t) c].process (rest);
        }
        double outL = 0, outR = 0;
        for (int k = 0; k < 3; ++k)
        {
            auto& B = b[(size_t) k];
            const double a = std::max (std::abs (band[k][0]), std::abs (band[k][1]));
            const double lvl = 20.0 * std::log10 (a + 1.0e-7);
            B.env = lvl > B.env ? lvl + B.att * (B.env - lvl) : lvl + B.rel * (B.env - lvl);
            const float gDb = gainDb (B.env) * depth;
            maxDown = std::max (maxDown, -gDb); maxUp = std::max (maxUp, gDb);
            const double g = std::exp (gDb * 0.1151293);
            outL += band[k][0] * g; outR += band[k][1] * g;
        }
        L = (float) outL; R = (float) outR;
    }
};

// ---------------------------------------------------------------- the morphing filter (stereo; SPREAD moves the sides apart)
class MorphFilter
{
public:
    void prepare (double rate)
    {
        fs = rate;
        for (auto& c : ch) c = Chan {};
        for (auto& c : ch)
        {
            c.comb.assign ((size_t) (fs / 12.0) + 4, 0.0f);
            for (auto& rb : c.rev) rb.assign ((size_t) (fs * 2.1 / 20.0) + 8, 0.0f);
            for (int k = 0; k < 2; ++k) c.diff[(size_t) k].assign ((size_t) (fs * 0.02) + 4, 0.0f);
        }
        ch[1].lfoPh = 0.25;   // the flanger's sweep: the right side a quarter turn later
    }
    void reset()
    {
        for (auto& c : ch)
        {
            for (auto& s : c.svf) s.reset();
            for (auto& s : c.ds) s.reset();
            for (auto& a : c.ap) a = 0;
            std::fill (c.comb.begin(), c.comb.end(), 0.0f); c.cpos = 0; c.fb = 0;
            for (auto& y : c.lad) y = 0;
            for (auto& rb : c.rev) std::fill (rb.begin(), rb.end(), 0.0f);
            for (auto& d : c.diff) std::fill (d.begin(), d.end(), 0.0f);
            for (auto& l : c.revLp) l = 0;
            c.ringPh = 0;
            c.rjPk[0].reset(); c.rjPk[1].reset();
        }
    }
    // set per block (or per chunk): type, cutoff (Hz), morph 0..1, spread semitones, res 0..1, drive dB
    void set (int type, double hz, double mph, double spread, double resonance, double driveDb)
    {
        t = type; morph = juce::jlimit (0.0, 1.0, mph); r = juce::jlimit (0.0, 1.0, resonance);
        driveG = juce::Decibels::decibelsToGain (driveDb);
        // the highest gain this filter can have: RESONATE divides by it, so a loop through the filter never runs away
        {
            const double q = 0.5 + 11.5 * r * r;
            switch (t)
            {
                case FClassic: peak = std::max (1.4, q * 1.02); break;
                case FNotchPeak: peak = 1.0 + std::max (0.0, 2.0 * morph - 1.0) * 5.0; break;
                case FVowel: peak = 1.6 * 1.1; break;
                case FComb: peak = 0.6 / std::max (0.05, 1.0 - std::abs ((2.0 * morph - 1.0) * (0.4 + 0.55 * r))); break;
                case FPhaser: peak = 0.5 * (1.0 + 1.0 / std::max (0.1, 1.0 - 0.85 * r)); break;
                case FScream: peak = (1.0 + 4.0 * morph) * (1.275 * (1.0 + 2.0 * morph) + 0.3 * (1.0 - morph)); break;   // its small-signal gain, input drive included
                case FLadder: { const double K = 3.5 * r; peak = (1.0 + 0.5 * K) / std::max (0.05, 1.0 - K / 4.0); break; }
                case FFlanger: peak = 0.5 * (1.0 + 1.0 / std::max (0.05, 1.0 - 0.92 * r)); break;
                case FReverb: peak = 0.45 / std::max (0.02, 1.0 - (0.55 + 0.43 * r)); break;
                case FDiffuser: peak = 1.0; break;                                  // an all-pass: unity everywhere
                case FRing: peak = 1.0; break;
                case FShear: peak = 1.9; break;
                case FReject: peak = std::pow (10.0, 0.9 * rejectPeakDb (r) / 20.0); break;   // the two edge peaks
                default: peak = 1.0; break;
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            const double f = juce::jlimit (20.0, fs * 0.45, hz * std::pow (2.0, (c == 0 ? -0.5 : 0.5) * spread / 12.0));
            auto& C = ch[(size_t) c];
            C.hz = f;
            if (t == FClassic || t == FNotchPeak) C.svf[0].set (fs, f, 0.5 + 11.5 * r * r);
            else if (t == FVowel)
            {
                // the five vowels' formants (Hz) and levels; morph glides A > E > I > O > U, cutoff shifts them all
                static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 2000, 2800 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                static const double A[5][3] = { { 1.0, 0.5, 0.25 }, { 1.0, 0.35, 0.3 }, { 1.0, 0.25, 0.3 }, { 1.0, 0.4, 0.2 }, { 1.0, 0.35, 0.15 } };
                const double pos = morph * 4.0; const int i0 = std::min (3, (int) pos); const double fr = pos - i0;
                const double shift = f / 800.0;
                for (int k = 0; k < 3; ++k)
                {
                    const double fk = (F[i0][k] * (1 - fr) + F[i0 + 1][k] * fr) * shift;
                    C.svf[(size_t) k].set (fs, fk, 3.0 + 14.0 * r);
                    C.vg[(size_t) k] = A[i0][k] * (1 - fr) + A[i0 + 1][k] * fr;
                }
            }
            else if (t == FComb) C.delay = juce::jlimit (2.0, (double) C.comb.size() - 3, fs / f);
            else if (t == FScream) C.svf[0].set (fs, f, 0.7 + 14.0 * r);
            else if (t == FLadder)
            {
                C.ladG = 1.0 - std::exp (-2.0 * kPi * std::min (f, fs * 0.42) / fs);
                C.ladK = 3.5 * r;              // just under self-oscillation
            }
            else if (t == FFlanger) C.delay = juce::jlimit (2.0, (double) C.comb.size() * 0.6, fs / f);
            else if (t == FReverb)
            {
                // four combs tuned from the cutoff (it sets the size: lower = bigger, darker room), damped in the loop
                static const double ratio[4] = { 1.0, 1.297, 1.593, 1.871 };
                for (int k = 0; k < 4; ++k) C.revD[(size_t) k] = juce::jlimit (8.0, (double) C.rev[(size_t) k].size() - 4, fs / f * ratio[k] * 0.5 * (c == 0 ? 1.0 : 1.013));
                C.revG = 0.55 + 0.43 * r;
                C.revDamp = std::exp (-2.0 * kPi * (1500.0 * std::pow (10.0, morph)) / fs);
            }
            else if (t == FDiffuser)
            {
                // DISPERSION: a stack of 2nd-order all-passes, all at the cutoff, matched to Serum 2's Diffusor from
                // renders of it: MORPH = STAGES, 1..64 in a straight line (50 % = 32); RES = the all-passes' Q on
                // Serum's curve (0 % 0.03, 50 % 0.68, 75 % 3.4, 100 % 17.5): around the middle the delay is a broad
                // hump below the cutoff; lower spreads it wider, higher narrows it into a long ringing peak.
                // Flat in level: MIX blends it with the dry sound for phasing
                const int nNew = diffuserStages (morph);
                for (int k = C.nDs; k < nNew; ++k) C.ds[(size_t) k].reset();     // stages coming in start quiet
                C.nDs = nNew;
                const double q = diffuserQ (r);
                for (int k = 0; k < C.nDs; ++k) C.ds[(size_t) k].setWide (fs, f, q);
            }
            else if (t == FRing) C.ringInc = f / fs;
            else if (t == FReject)
            {   // REJECT: a band taken out around the cutoff, with a resonant peak on each edge (the Serum kind).
                // Two notch stages in a row (each the sound minus its own band, so the cut in the middle is total and
                // everything well outside stays flat), then a bell on each edge. MORPH (WIDTH): the band, a fifth of an
                // octave to four octaves, so the peaks move apart; RES: how high the peaks stand (0: a plain cut)
                const double oct = 0.2 + (4.0 - 0.2) * morph, h = std::pow (2.0, 0.5 * oct);
                const double q = 1.0 / (h - 1.0 / h);
                C.svf[0].setWide (fs, f, q); C.svf[1].setWide (fs, f, q);
                const double g = rejectPeakDb (r), qb = 0.9 + 5.0 * r;
                C.rjPeaks = g > 0.05;
                if (C.rjPeaks) { C.rjPk[0].bell (fs, juce::jlimit (20.0, fs * 0.45, f / h), qb, g); C.rjPk[1].bell (fs, juce::jlimit (20.0, fs * 0.45, f * h), qb, g); }
            }
            else if (t == FShear)
            {
                // two resonant peaks that move apart around the cutoff as MORPH goes up (up to an octave and a half each way)
                const double split = std::pow (2.0, 1.5 * morph);
                C.svf[0].set (fs, juce::jlimit (20.0, fs * 0.45, f / split), 1.0 + 12.0 * r);
                C.svf[1].set (fs, juce::jlimit (20.0, fs * 0.45, f * split), 1.0 + 12.0 * r);
                C.svf[2].set (fs, juce::jlimit (20.0, fs * 0.45, f / split), 0.7);
            }
            else if (t == FPhaser)
            {
                for (int k = 0; k < 6; ++k)
                {
                    const double fk = juce::jlimit (20.0, fs * 0.45, f * std::pow (2.0, (k - 2.5) * (0.15 + 0.6 * morph)));
                    const double tn = std::tan (kPi * fk / fs);
                    C.apc[(size_t) k] = (tn - 1.0) / (tn + 1.0);
                }
            }
        }
    }
    inline float process (int c, float xin)
    {
        auto& C = ch[(size_t) c];
        const double x = driveG > 1.001 ? std::tanh (xin * driveG) / std::tanh (driveG) : (double) xin;
        double lp, bp, hp, y = x;
        switch (t)
        {
            case FClassic:
            {
                C.svf[0].process (x, lp, bp, hp);
                const double m = morph * 2.0;
                y = m <= 1.0 ? lp * (1 - m) + bp * m * 1.4 : bp * 1.4 * (2 - m) + hp * (m - 1);
                break;
            }
            case FReject:
            {
                C.svf[0].process (x, lp, bp, hp);
                const double y1 = x - C.svf[0].k * bp;
                C.svf[1].process (y1, lp, bp, hp);
                y = y1 - C.svf[1].k * bp;
                if (C.rjPeaks) y = C.rjPk[1].process (C.rjPk[0].process (y));
                break;
            }
            case FNotchPeak:
            {
                C.svf[0].process (x, lp, bp, hp);
                const double k = 1.0 / (0.5 + 11.5 * r * r);
                // k * bp is the band at unity gain: MORPH 0 takes it all out (a full notch), 0.5 is flat, 1 adds it
                // five times over (a +15.6 dB peak)
                y = morph < 0.5 ? x - (1.0 - 2.0 * morph) * k * bp : x + (2.0 * morph - 1.0) * 5.0 * k * bp;
                break;
            }
            case FVowel:
            {
                // each formant a band-pass with a peak of 1 (bp * k), weighted by the vowel's levels
                double s = 0;
                for (int k = 0; k < 3; ++k) { C.svf[(size_t) k].process (x, lp, bp, hp); s += bp * C.svf[(size_t) k].k * C.vg[(size_t) k]; }
                y = s * 1.6;
                break;
            }
            case FComb:
            {
                const double pol = 2.0 * morph - 1.0, g = pol * (0.4 + 0.55 * r);
                const int n = (int) C.comb.size();
                double rp = C.cpos - C.delay; while (rp < 0) rp += n;
                const int i0 = (int) rp; const double fr = rp - i0;
                const double d = C.comb[(size_t) i0] * (1 - fr) + C.comb[(size_t) ((i0 + 1) % n)] * fr;
                const double v = x + g * d;
                C.comb[(size_t) C.cpos] = (float) std::tanh (v);
                C.cpos = (C.cpos + 1) % n;
                y = 0.6 * v;
                break;
            }
            case FPhaser:
            {
                double v = x + 0.85 * r * C.fb;
                for (int k = 0; k < 6; ++k)
                {
                    const double a = C.apc[(size_t) k], o = a * v + C.ap[(size_t) k];
                    C.ap[(size_t) k] = v - a * o; v = o;
                }
                C.fb = v;
                y = 0.5 * (x + v);
                break;
            }
            case FScream:
            {
                // a band-pass that screams: driven into its own loop, the loop clipped so it never blows up
                const double u = x * (1.0 + 4.0 * morph);
                C.svf[0].process (u, lp, bp, hp);
                C.svf[0].ic1 = std::tanh (C.svf[0].ic1 * 0.8) / 0.8;
                const double k = C.svf[0].k;
                y = std::tanh (1.5 * bp * k * (1.0 + 2.0 * morph)) * 0.85 + std::tanh (lp * k) * 0.3 * (1.0 - morph);
                break;
            }
            case FLadder:
            {
                // four one-pole stages with feedback (a transistor ladder): MORPH from 2 poles (12 dB) to 4 (24 dB)
                const double u = std::tanh (x - C.ladK * C.lad[3]);
                C.lad[0] += C.ladG * (u - C.lad[0]);
                C.lad[1] += C.ladG * (C.lad[0] - C.lad[1]);
                C.lad[2] += C.ladG * (C.lad[1] - C.lad[2]);
                C.lad[3] += C.ladG * (C.lad[2] - C.lad[3]);
                y = (C.lad[1] * (1.0 - morph) + C.lad[3] * morph) * (1.0 + 0.5 * C.ladK);
                break;
            }
            case FFlanger:
            {
                // a short delay swept slowly (MORPH sets how far), fed back (RES), mixed with the input
                C.lfoPh += 0.18 / fs; if (C.lfoPh >= 1.0) C.lfoPh -= 1.0;
                const int n = (int) C.comb.size();
                const double d = juce::jlimit (2.0, (double) n - 3, C.delay * (1.0 + 0.45 * morph * std::sin (2.0 * kPi * C.lfoPh)));
                double rp = C.cpos - d; while (rp < 0) rp += n;
                const int i0 = (int) rp; const double fr = rp - i0;
                const double dl = C.comb[(size_t) i0] * (1 - fr) + C.comb[(size_t) ((i0 + 1) % n)] * fr;
                C.comb[(size_t) C.cpos] = (float) std::tanh (x + 0.92 * r * dl);
                C.cpos = (C.cpos + 1) % n;
                y = 0.5 * (x + dl);
                break;
            }
            case FReverb:
            {
                // a small tuned room: four damped combs, then two diffusers
                double sum = 0;
                for (int k = 0; k < 4; ++k)
                {
                    auto& b = C.rev[(size_t) k];
                    const int n = (int) b.size();
                    double rp = C.revPos - C.revD[(size_t) k]; while (rp < 0) rp += n;
                    const int i0 = (int) rp; const double fr = rp - i0;
                    const double d = b[(size_t) i0] * (1 - fr) + b[(size_t) ((i0 + 1) % n)] * fr;
                    C.revLp[(size_t) k] = d + C.revDamp * (C.revLp[(size_t) k] - d);
                    b[(size_t) (C.revPos % n)] = (float) std::tanh (x + C.revG * C.revLp[(size_t) k]);
                    sum += d;
                }
                C.revPos = (C.revPos + 1) % (int) C.rev[0].size();
                double v = sum * 0.25;
                for (int k = 0; k < 2; ++k)
                {
                    auto& b = C.diff[(size_t) k];
                    const int len = std::max (4, (int) (b.size() * (k == 0 ? 0.37 : 0.83)) - 2);
                    const int rpos = (C.diffPos - len + (int) b.size()) % (int) b.size();
                    const double dd = b[(size_t) rpos], o = -0.6 * v + dd;
                    b[(size_t) C.diffPos] = (float) (v + 0.6 * o);
                    v = o;
                }
                C.diffPos = (C.diffPos + 1) % (int) C.diff[0].size();
                y = v;
                break;
            }
            case FDiffuser:
            {
                // each stage: the state-variable all-pass (x - 2k * band): unity at every frequency, and smooth when
                // the cutoff moves (no zipper or clicks under an LFO)
                double v = x;
                for (int k = 0; k < C.nDs; ++k)
                {
                    double lp, bp, hp;
                    auto& sv = C.ds[(size_t) k];
                    sv.process (v, lp, bp, hp);
                    v = v - 2.0 * sv.k * bp;
                }
                y = v;
                break;
            }
            case FRing:
            {
                // ring modulation with a carrier at the cutoff: MORPH from sine to square, RES adds the sound back (towards tremolo)
                C.ringPh += C.ringInc; if (C.ringPh >= 1.0) C.ringPh -= 1.0;
                const double sn = std::sin (2.0 * kPi * C.ringPh), sq = std::tanh (sn * (1.0 + 20.0 * morph)) / std::tanh (1.0 + 20.0 * morph);
                const double car = sn + (sq - sn) * morph;
                y = x * (car * (1.0 - r) + (0.5 + 0.5 * car) * r);
                break;
            }
            case FShear:
            {
                // SHEAR's own: the tone cut in two. Two saturated resonant peaks that split apart, over a little low body
                double l0, b0, h0, l1, b1, h1, l2, b2, h2;
                C.svf[0].process (x, l0, b0, h0);
                C.svf[1].process (x, l1, b1, h1);
                C.svf[2].process (x, l2, b2, h2);
                y = 0.75 * (std::tanh (1.3 * b0 * C.svf[0].k) + std::tanh (1.3 * b1 * C.svf[1].k)) + 0.3 * l2;
                break;
            }
            default: break;
        }
        return (float) y;
    }
    double hzOf (int c) const { return ch[(size_t) c].hz; }
    double loopGain() const { return 0.999 / peak; }

private:
    struct Chan
    {
        std::array<SVF, 3> svf; std::array<double, 3> vg { 1, 0.5, 0.25 };
        std::array<double, 16> ap {}, apc {}; double fb = 0; int nAp = 6;
        std::array<SVF, 64> ds {}; int nDs = 1;
        std::vector<float> comb; int cpos = 0; double delay = 100;
        double hz = 800;
        std::array<double, 4> lad {}; double ladG = 0.1, ladK = 0;
        double lfoPh = 0;
        std::array<std::vector<float>, 4> rev; std::array<double, 4> revD { 100, 130, 160, 190 }, revLp {}; int revPos = 0; double revG = 0.7, revDamp = 0.5;
        std::array<std::vector<float>, 2> diff; int diffPos = 0;
        double ringPh = 0, ringInc = 0.01;
        std::array<Biquad, 2> rjPk; bool rjPeaks = false;                    // REJECT: the edge peaks
    };
    double fs = 48000, morph = 0.3, r = 0.4, driveG = 1, peak = 1; int t = FVowel;
    std::array<Chan, 2> ch;
};

// ---------------------------------------------------------------- one slice: drive, type, auto level, level, mix
// ---------------------------------------------------------------- CYCLE: BEND and SYNC, like a synth's warp modes
// A synth knows where each cycle of its wave starts; an effect has to find it. The cycles are found on the sound
// itself (rising zero crossings of its low end, kept only while they come at a steady rate), the sound waits a fixed
// look-ahead (so a whole cycle is in hand), and each cycle is read back through a warp of its phase:
//   BEND: the cycle's phase bent (CHARACTER: - towards the end, +/- towards the middle, + towards the start)
//   SYNC: the cycle re-read RATIO times faster, starting over with every real cycle (CHARACTER: a window that softens it)
// For pitched, one-note sounds (808s, bass, leads). Where no steady cycle is found (chords, noise, silence) the warp
// fades out and the sound passes as it is. Both sides share the cycles (the image stays put).
class CycleWarp
{
public:
    void prepare (double rate)
    {
        fs = rate;
        look = (int) std::lround (0.040 * fs);                                // 40 ms: whole cycles down to 25 Hz
        size = 1; while (size < look * 2 + 256) size <<= 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        for (auto& lv : mip) for (auto& b : lv) b.assign ((size_t) size, 0.0f);
        makeMipFilters();
        bRing.assign ((size_t) size, 0.0f);
        lpA = (float) (1.0 - std::exp (-2.0 * kPi * 300.0 / fs));
        envR = (float) std::exp (-1.0 / (0.08 * fs));
        confK = (float) (1.0 - std::exp (-1.0 / (0.012 * fs)));
        ctlK = (float) (1.0 - std::exp (-1.0 / (0.004 * fs)));
        speedK = 1.0;   // no glide: PD swings its speed within each of B's cycles, a lag would pick the wrong copy at the peaks
        dcR = std::exp (-2.0 * kPi * 5.0 / fs);
        lenK = 1.0 - std::exp (-1.0 / (0.003 * fs));
        pllK = 1.0 - std::exp (-1.0 / (0.002 * fs));
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& lv : mip) for (auto& b : lv) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& l : mipLine) l.fill (0.0f);
        speed = 1.0; rpPrev = 0.0; rpPrevOk = false; lenGlide = 0.0; plAcc = -1.0; dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0;
        n = 0; lp1 = lp2 = lp3 = lpPrev = 0; env = 0; armed = false;
        nm = 0; seg = 0; lastS0 = 0; lastLen = 0; lastPeriod = 0; steady = 0; conf = 0;
        curS0 = -1.0; slave = 0.0; amtNow = chrNow = -1.0f; phB = 0.0;
        std::fill (bRing.begin(), bRing.end(), 0.0f);
    }
    int latency() const { return look; }

    // x: 2 x num, in place. amount 0..1 (DRIVE), chr 0..1 (CHARACTER)
    void process (float* const* x, int num, int type, float amount, float chr)
    {
        if (amtNow < 0.0f) { amtNow = amount; chrNow = chr; }
        for (int i = 0; i < num; ++i)
        {
            // the controls glide sample by sample (an LFO or ENV on them never steps the warp)
            amtNow += (amount - amtNow) * ctlK; chrNow += (chr - chrNow) * ctlK;
            const float mono = 0.5f * (x[0][i] + x[1][i]);
            buf[0][(size_t) (n & (size - 1))] = x[0][i];
            buf[1][(size_t) (n & (size - 1))] = x[1][i];
            writeMips();
            findCycles (mono);
            // the sound from `look` samples ago, read through its cycle's warp
            const double t = (double) (n - look);
            double rp = t, rpB = t; float win = 1.0f, wB = 0.0f;
            const bool have = locate (t);
            const float want = have && steady >= 2 ? 1.0f : 0.0f;
            conf += (want - conf) * confK;
            // the cycle to warp: the one found, or (while the warp fades out after losing it) the last one found,
            // carried on at the same length, so the warp never lets go in one step
            double s0 = 0, s1 = 0;
            bool use = false;
            if (have) { s0 = mk[(size_t) (seg % kM)]; s1 = mk[(size_t) ((seg + 1) % kM)]; lastS0 = s0; lastLen = s1 - s0; use = true; }
            else if (lastLen > 0.0)
            {
                const double k = std::floor ((t - lastS0) / lastLen);
                s0 = lastS0 + k * lastLen; s1 = s0 + lastLen; use = true;
            }
            // a new real cycle: the re-read starts over, from where the cycle really began (between two samples:
            // starting it on the sample instead would jitter each restart by up to one sample, a grit between the notes)
            if (use && s0 != curS0) { curS0 = s0; slave = std::max (0.0, t - s0) * (1.0 + 7.0 * amtNow) / std::max (1.0, s1 - s0); }
            if (use && conf > 1.0e-4f)
            {
                const double len = s1 - s0;
                const double ph = juce::jlimit (0.0, 1.0, (t - s0) / len);
                double wp;
                if (type == CycleSync)
                {
                    // the re-read's phase runs on at RATIO x the cycle's speed (so a moving RATIO changes the speed,
                    // never jumps the position), and starts over with each real cycle
                    const double ratio = 1.0 + 7.0 * amtNow;
                    wp = std::fmod (slave, 1.0);
                    // each re-read inside the cycle starts over at its beginning: where the cycle's end and start do
                    // not meet (a note starting, a slide), a 0.4 ms crossfade from the material just before the start
                    {
                        const double D = 0.0004 * fs, toWrap = (1.0 - wp) * len / ratio;
                        const bool lastLap = toWrap >= s1 - t;                                  // the real end comes first
                        if (toWrap < D && ! lastLap)
                        {
                            wB = (float) (0.5 - 0.5 * std::cos (kPi * (1.0 - toWrap / D)));
                            rpB = t + (double) conf * ((s0 + (wp - 1.0) * len) - t);
                        }
                    }
                    // the window: none (hard sync) to a full raised cosine over the real cycle (soft)
                    const float hann = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * ph));
                    win = 1.0f - chrNow * conf * (1.0f - hann);
                    // the restart at the end of each real cycle: a 0.4 ms crossfade into the next cycle's start
                    // (the edge of hard sync stays; the raw one-sample step, which would alias, goes)
                    const double toEnd = s1 - t, D = 0.0004 * fs;
                    if (toEnd < D)
                    {
                        wB = (float) (0.5 - 0.5 * std::cos (kPi * (1.0 - toEnd / D)));
                        rpB = t + (double) conf * ((s1 + (t - s1) * ratio) - t);
                    }
                }
                else wp = bend (ph, amtNow, chrNow);
                if (type == CycleSync) slave += (1.0 + 7.0 * amtNow) / len;
                rp = t + (double) conf * ((s0 + wp * len) - t);
            }
            // how fast the sound is being read right now (SYNC: RATIO x inside the cycle; BEND: the slope of the bend)
            const double sp = type == CycleSync ? 1.0 + (double) conf * 7.0 * amtNow : trackSpeed (rp);
            if (type == CycleSync) trackSpeed (rp);
            const float lv = levelFor (sp);
            for (int c = 0; c < 2; ++c)
            {
                float y = readBL (c, rp, lv);
                if (wB > 0.0f) y += wB * (readBL (c, rpB, lv) - y);
                x[c][i] = dcBlock (c, y * win, conf);     // only where a cycle is being warped (noise, drums pass as they are)
            }
            ++n;
        }
    }
    // PD, as Serum 2's PD warp (measured from renders of it): the sound's phase moved by the carrier B,
    // 8 x DEPTH^4 cycles at most (DEPTH 50 %: half a cycle; 100 %: eight). Locked to the sound's own cycles where it
    // has them, so any depth works (the phase wraps inside the cycle, as in an oscillator); where it has none
    // (drums, chords) plain phase modulation through the look-ahead, at most +-38 ms.
    // carrierHz: B's frequency (the carrier tab x RATIO); shape: CarSine..CarSquare; side: B from the sidechain
    // lockRatio > 0 (the carrier follows the sound's pitch): where the cycles are found, B runs locked to them at
    // that ratio, as two oscillators started together (a steady timbre, no slow drift between the two)
    void processPD (float* const* x, int num, float depth, double carrierHz, int shape, const float* side, float sideNorm, double lockRatio = 0.0)
    {
        if (amtNow < 0.0f) amtNow = depth;
        const double inc = juce::jlimit (0.0, 0.45, carrierHz / fs);
        for (int i = 0; i < num; ++i)
        {
            amtNow += (depth - amtNow) * ctlK;
            const float mono = 0.5f * (x[0][i] + x[1][i]);
            buf[0][(size_t) (n & (size - 1))] = x[0][i];
            buf[1][(size_t) (n & (size - 1))] = x[1][i];
            writeMips();
            findCycles (mono);
            // B, the modulator (band-limited edges, like a wavetable's)
            double b;
            if (side != nullptr) b = juce::jlimit (-1.5, 1.5, (double) side[i] / sideNorm);
            else
            {
                switch (shape)
                {
                    case CarTri: b = 1.0 - 4.0 * std::abs (phB - 0.5); break;
                    case CarSaw: b = 2.0 * phB - 1.0 - blep (phB, inc); break;
                    case CarSquare: b = (phB < 0.5 ? 1.0 : -1.0) + blep (phB, inc) - blep (std::fmod (phB + 0.5, 1.0), inc); break;
                    default: b = std::sin (2.0 * kPi * phB); break;
                }
                phB += inc; if (phB >= 1.0) phB -= 1.0;
            }
            // B is needed where the sound is read (look samples later): it waits in a ring like the sound
            bRing[(size_t) (n & (size - 1))] = (float) b;
            const double t = (double) (n - look);
            const double bt = bRing[(size_t) ((n - look) & (size - 1))];
            const bool have = locate (t);
            conf += ((have && steady >= 2 ? 1.0f : 0.0f) - conf) * confK;
            const double lenRaw = have ? mk[(size_t) ((seg + 1) % kM)] - mk[(size_t) (seg % kM)] : (lastLen > 0.0 ? lastLen : fs / std::max (20.0, carrierHz));
            if (have) { lastS0 = mk[(size_t) (seg % kM)]; lastLen = lenRaw; }
            // the phase shift is a share of the cycle's length: that length glides (3 ms), so a new note, or the lock
            // coming and going, never moves the read point in one step (each such step was a click)
            if (lenGlide <= 0.0) lenGlide = lenRaw;
            lenGlide += (lenRaw - lenGlide) * lenK;
            const double lenNow = lenGlide;
            double bUse = bt;
            // locked to the cycles: also where the finder misses a moment (a note's start), the lock's phase runs on
            // from the last cycle found, and only the confidence (a 12 ms glide) hands B back to the free carrier.
            // (Dropping to the free carrier at once moved the read point in one step: clicks at note changes)
            if (lockRatio > 0.0 && side == nullptr && lastLen > 0.0 && (have || conf > 1.0e-4f))
            {
                // the cycle's true start: the crossings are found on a low-passed copy, which lags the sound by
                // 3 x atan (f / 300 Hz) at its pitch
                const double lag = 3.0 * std::atan ((fs / lenRaw) / 300.0) / (2.0 * kPi);
                const double ph = (t - lastS0) / lenRaw + lag;
                // where B sits in A's cycle, as in Serum (measured: its A and B tables start at fixed phases,
                // about -2.16 and -2.60 rad, so B = rB(phiA - a0) + b0)
                constexpr double a0 = -2.16 / (2.0 * kPi), b0 = -2.60 / (2.0 * kPi);
                double target = std::fmod (lockRatio * ((double) (seg % 64) + ph - a0) + b0, 1.0);
                if (target < 0.0) target += 1.0;
                // B's locked phase runs on its own at the cycle's rate and is pulled onto the cycle (2 ms): the same
                // place in steady notes, but where the cycles change (a new note, the lock coming or going) it can
                // never jump, and a jump in B was a jump in the read point: a click
                if (plAcc < 0.0) plAcc = target;
                plAcc += lockRatio / lenRaw;
                if (have) { double e = target - plAcc; e -= std::round (e); plAcc += e * pllK; }
                plAcc -= std::floor (plAcc);
                const double pl = plAcc;
                double bl;
                switch (shape)
                {
                    case CarTri: bl = 1.0 - 4.0 * std::abs (pl - 0.5); break;
                    case CarSaw: bl = 2.0 * pl - 1.0 - blep (pl, edgeW * lockRatio / lenRaw); break;
                    case CarSquare: bl = (pl < 0.5 ? 1.0 : -1.0) + blep (pl, edgeW * lockRatio / lenRaw) - blep (std::fmod (pl + 0.5, 1.0), edgeW * lockRatio / lenRaw); break;
                    default: bl = std::sin (2.0 * kPi * pl); break;
                }
                bUse = bt + (double) conf * (bl - bt);
            }
            const double off = 8.0 * std::pow ((double) amtNow, 4.0) * bUse;          // cycles
            // locked: the phase moves inside the cycle (wrapping by whole cycles, so any depth fits)
            double shift = off * lenNow;
            const double lim = (double) look - 4.0 - (double) kMipDelay;   // the filtered copies are ready kMipDelay later
            if (std::abs (shift) > lim && lenNow < lim) shift -= std::round (shift / lenNow) * lenNow;
            shift = juce::jlimit (-lim, lim, shift);
            // unlocked: the same, but it cannot wrap (no cycle): held inside the look-ahead
            const double shiftFree = juce::jlimit (-lim, lim, off * lenNow);
            const double rp = t + (double) conf * shift + (1.0 - (double) conf) * shiftFree;
            // the speed from the position before the whole-cycle wraps (those are jumps, not speed)
            const double rpRaw = t + (double) conf * off * lenNow + (1.0 - (double) conf) * shiftFree;
            const float lv = levelFor (trackSpeed (rpRaw, 0.5 * (double) look));
            for (int c = 0; c < 2; ++c) x[c][i] = dcBlock (c, readBL (c, rp, lv), 1.0f);
            ++n;
        }
    }
    static double blep (double t, double dt)
    {
        if (dt <= 0.0) return 0.0;
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    // the bend of one cycle's phase: CHARACTER 0 = BEND - (towards the end), 0.5 = BEND +/- (towards the middle), 1 = BEND +
    static double bend (double ph, double amount, double chr)
    {
        const double g = 1.0 + 5.0 * amount;
        const double minus = std::pow (ph, g);
        const double plus = 1.0 - std::pow (1.0 - ph, g);
        const double mid = ph < 0.5 ? 0.5 * std::pow (2.0 * ph, g) : 1.0 - 0.5 * std::pow (2.0 * (1.0 - ph), g);
        return chr < 0.5 ? minus + (mid - minus) * (chr * 2.0) : mid + (plus - mid) * (chr * 2.0 - 1.0);
    }
    float confidence() const { return conf; }

private:
    static constexpr int kM = 64;
    // ---- band-limited reading. Reading the sound faster than it was written (SYNC up to 8x, a steep BEND, PD) moves
    // everything up by that factor, and what lands above half the sample rate folds back down as grit that belongs to
    // no note. So the sound is also kept low-passed at 1/2, 1/4 .. 1/64 of the band (linear phase, all with the
    // same delay), and each read takes the copy that fits its speed, blended between two (like a wavetable's mipmaps)
    static constexpr int kLv = 6, kMipTaps = 511, kMipDelay = (kMipTaps - 1) / 2;
    void makeMipFilters()
    {
        for (int k = 0; k < kLv; ++k)
        {
            const double fc = 0.5 / std::pow (2.0, k + 1) * 0.94;          // of fs: just under 1/2, 1/4, 1/8, 1/16 of Nyquist
            const int half = std::min (kMipDelay, 16 << k);                 // longer for the lower copies (sharper)
            double sum = 0.0;
            for (int m = 0; m < kMipTaps; ++m)
            {
                const int d = m - kMipDelay;
                double h = 0.0;
                if (std::abs (d) <= half)
                {
                    const double sinc = d == 0 ? 2.0 * fc : std::sin (2.0 * kPi * fc * d) / (kPi * d);
                    const double w = 0.42 + 0.5 * std::cos (kPi * d / (half + 1)) + 0.08 * std::cos (2.0 * kPi * d / (half + 1));   // Blackman
                    h = sinc * w;
                }
                mipH[(size_t) k][(size_t) m] = (float) h; sum += h;
            }
            for (auto& h : mipH[(size_t) k]) h = (float) (h / sum);
            mipHalf[(size_t) k] = half;
        }
    }
    // the copies for the sample kMipDelay back (the newest one they can be sure of). The last kMipTaps input
    // samples sit in a straight line (each written twice, kMipTaps apart), so each filter is one plain dot product
    // the compiler turns into vector code
    void writeMips()
    {
        const long long centre = n - kMipDelay;
        const int hp = (int) (n % kMipTaps);
        for (int c = 0; c < 2; ++c)
        {
            auto& line = mipLine[(size_t) c];
            const float v = buf[(size_t) c][(size_t) (n & (size - 1))];
            line[(size_t) hp] = v; line[(size_t) (hp + kMipTaps)] = v;
            const float* win = line.data() + hp + 1;                      // oldest .. newest: win[kMipDelay] is the centre
            for (int k = 0; k < kLv; ++k)
            {
                const int half = mipHalf[(size_t) k];
                const float* h = mipH[(size_t) k].data() + kMipDelay - half;
                const float* xw = win + kMipDelay - half;
                const int len = 2 * half + 1;
                // eight running sums side by side (the order of a float sum is fixed, so the compiler cannot make
                // these lanes itself)
                float lane[8] {};
                int m = 0;
                for (; m + 8 <= len; m += 8) for (int j = 0; j < 8; ++j) lane[j] += h[m + j] * xw[m + j];
                float acc = ((lane[0] + lane[1]) + (lane[2] + lane[3])) + ((lane[4] + lane[5]) + (lane[6] + lane[7]));
                for (; m < len; ++m) acc += h[m] * xw[m];
                mip[(size_t) k][(size_t) c][(size_t) (centre & (size - 1))] = acc;
            }
        }
    }
    // the read speed, from how far the read position moved (jumps, where a cycle wraps, are skipped), glided over 0.3 ms
    double trackSpeed (double rp, double maxJump = 24.0)
    {
        double sp = speed;
        if (rpPrevOk) { const double d = std::abs (rp - rpPrev); if (d < maxJump) sp = d; }
        rpPrev = rp; rpPrevOk = true;
        speed += (sp - speed) * speedK;
        return speed;
    }
    // which copy: 0 = the full sound, k = low-passed to 1 / 2^k (a little on the safe side)
    // at normal speed the full sound (a warp at 0 passes it untouched); the safety margin comes in as the speed rises
    float levelFor (double sp) const
    {
        const double o = std::log2 (std::max (1.0, sp));
        return (float) juce::jlimit (0.0, (double) kLv, o + 0.6 * juce::jlimit (0.0, 1.0, 2.0 * o));
    }
    float readBL (int c, double pos, float lv) const
    {
        // where the filtered copies are not ready yet (a read within kMipDelay of now), the full sound
        const double room = (double) (n - kMipDelay - 3) - pos;
        lv *= (float) juce::jlimit (0.0, 1.0, room / 32.0);
        if (lv <= 0.001f) return read (buf[(size_t) c], pos);
        const int i0 = std::min ((int) lv, kLv); const float f = lv - (float) i0;
        auto lev = [&] (int k) { return k == 0 ? read (buf[(size_t) c], pos) : read (mip[(size_t) (k - 1)][(size_t) c], pos); };
        const float a = lev (i0);
        return f > 0.001f && i0 < kLv ? a + f * (lev (i0 + 1) - a) : a;
    }
    // a gentle DC block (5 Hz): a bent or re-read cycle is lopsided, and its offset is only lost headroom. It comes
    // in with the warp (none at 0, full from 5 %), so a warp at 0 passes the sound untouched, lows' phase and all
    float dcBlock (int c, float v, float engaged)
    {
        dcY[c] += (1.0 - dcR) * ((double) v - dcY[c]);                       // the offset (a 5 Hz low-pass)
        const double w = juce::jlimit (0.0, 1.0, 20.0 * (double) amtNow) * (double) engaged;
        return (float) ((double) v - w * dcY[c]);
    }
    std::array<std::array<std::vector<float>, 2>, kLv> mip;
    std::array<std::array<float, kMipTaps>, kLv> mipH {};
    std::array<std::array<float, kMipTaps * 2>, 2> mipLine {};
    std::array<int, kLv> mipHalf {};
    double speed = 1.0, rpPrev = 0.0, speedK = 0.07; bool rpPrevOk = false;
    double lenGlide = 0.0, lenK = 0.01, plAcc = -1.0, pllK = 0.01;
    double dcX[2] {}, dcY[2] {}, dcR = 0.9993;
    // rising zero crossings of the low end (three one-pole low-passes), with hysteresis, kept while the rate is steady
    void findCycles (float mono)
    {
        lp1 += lpA * (mono - lp1); lp2 += lpA * (lp1 - lp2); lp3 += lpA * (lp2 - lp3);
        const float v = lp3;
        const float a = std::abs (v);
        env = a > env ? a : env * envR;
        if (v < -0.25f * env) armed = true;
        if (armed && lpPrev < 0.0f && v >= 0.0f && env > 3.0e-4f)
        {
            const double at = (double) (n - 1) + (double) (-lpPrev / (v - lpPrev + 1.0e-12f));
            const double last = nm > 0 ? mk[(size_t) ((nm - 1) % kM)] : -1.0e9;
            const double period = at - last;
            if (period > fs / 2000.0)                                           // nothing above 2 kHz
            {
                // steady: about the same length as the last cycle, AND it looks like the last cycle (noise has
                // crossings at chance intervals now and then, but its cycles never resemble each other)
                const bool sameLength = period < (double) look && lastPeriod > 0 && std::abs (period - lastPeriod) < 0.15 * lastPeriod;
                if (sameLength && similar (at, period) > 0.8) steady = std::min (steady + 1, 8);
                else steady = period < (double) look ? 1 : 0;
                lastPeriod = period < (double) look ? period : 0;
                mk[(size_t) (nm % kM)] = at; ++nm;
                armed = false;
            }
        }
        // a cycle that runs far too long: not pitched any more
        if (nm > 0 && (double) n - mk[(size_t) ((nm - 1) % kM)] > (double) look) steady = 0;
        lpPrev = v;
    }
    // how alike the cycle just ended is to the one before it (normalised correlation of the two, both sides summed)
    float similar (double at, double period) const
    {
        const long long P = (long long) std::lround (period), end = (long long) std::floor (at);
        if (P < 4 || end - 2 * P < n - (long long) size + 8) return 0.0f;
        double xy = 0, xx = 0, yy = 0;
        for (long long k = 0; k < P; ++k)
        {
            const long long a = end - k, b = end - P - k;
            const double x = (double) buf[0][(size_t) (a & (size - 1))] + buf[1][(size_t) (a & (size - 1))];
            const double y = (double) buf[0][(size_t) (b & (size - 1))] + buf[1][(size_t) (b & (size - 1))];
            xy += x * y; xx += x * x; yy += y * y;
        }
        return (float) (xy / std::sqrt (xx * yy + 1.0e-30));
    }
    // the cycle holding time t: markers seg and seg + 1 around it (both known), and not too far apart
    bool locate (double t)
    {
        if (nm < 2) return false;
        if (seg < nm - kM + 1) seg = nm - kM + 1;
        if (seg < 0) seg = 0;
        while (seg + 1 < nm && mk[(size_t) ((seg + 1) % kM)] <= t) ++seg;
        if (seg + 1 >= nm) return false;
        const double s0 = mk[(size_t) (seg % kM)], s1 = mk[(size_t) ((seg + 1) % kM)];
        return t >= s0 && t < s1 && s1 - s0 < (double) look;
    }
    // 4-point Hermite from the history
    float read (int c, double pos) const { return read (buf[(size_t) c], pos); }
    float read (const std::vector<float>& b, double pos) const
    {
        const long long i1 = (long long) std::floor (pos);
        const float f = (float) (pos - (double) i1);
        auto at = [&] (long long k) { return b[(size_t) (k & (long long) (size - 1))]; };
        const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    double fs = 48000; int look = 1920, size = 4096; long long n = 0;
    std::array<std::vector<float>, 2> buf;
    float lpA = 0.04f, lp1 = 0, lp2 = 0, lp3 = 0, lpPrev = 0, env = 0, envR = 0.999f, confK = 0.002f, conf = 0;
    bool armed = false;
    std::array<double, kM> mk {}; long long nm = 0, seg = 0; double lastS0 = 0, lastLen = 0, curS0 = -1.0, slave = 0.0;
    float amtNow = -1.0f, chrNow = -1.0f, ctlK = 0.005f;
    std::vector<float> bRing; double phB = 0.0;
    double edgeW = 1.0;   // B's saw / square edges, in samples (1 matched Serum's PD best, measured at 30 / 70 %)
    double lastPeriod = 0; int steady = 0;
};

class SliceProc
{
public:
    void prepare (double rate, int maxBlock)
    {
        fs = rate; block = maxBlock;
        for (int i = 0; i < kOsChoices; ++i)
        {
            // 0..2: 2x / 4x / 8x with linear-phase filters. 3: LOW LATENCY, 2x with fast (IIR) filters: a few samples
            os[(size_t) i] = i == kOsLow ? std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true)
                                         : std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            os[(size_t) i]->initProcessing ((size_t) block);
            osLat[(size_t) i] = (int) std::lround (os[(size_t) i]->getLatencyInSamples());
        }
        spectral.prepare (fs);
        specLat = spectral.getLatency();
        filter.prepare (fs);
        work.setSize (2, block); clean.setSize (2, block);
        modLat = (int) std::lround (kModMaxDelaySec * fs);
        for (auto& b : fmBuf) b.assign ((size_t) (modLat * 8 * 2 + 64), 0.0f);
        carBuf.assign ((size_t) block * 8 + 8, 0.0f);
        cycle.prepare (fs);
        const int maxLat = std::max ({ specLat, osLat[2] + modLat, cycle.latency(), 1 }) + 8;
        for (auto& d : cleanDelay) d.prepare (maxLat);
        for (auto& d : alignDelay) d.prepare (maxLat);
        rate_ = 0; lastType = -1;
        reset();
    }
    void reset()
    {
        for (auto& o : os) if (o) o->reset();
        cycle.reset();
        for (auto& c : circ) c = CircState {};
        for (auto& b : emph) b.reset();
        for (auto& d : dc) d = 0;
        filter.reset();
        msIn = msOut = 1e-6f; autoG = 1.0f; gNow = 1.0f;
        for (auto& b : fmBuf) std::fill (b.begin(), b.end(), 0.0f);
        fmPos = {}; carPh = 0; dLast = -1.0f; devNow = -1.0;
    }
    // the slice's own latency with these settings (before it is lined up with the others)
    int latencyFor (int type, int osIdx) const
    {
        const int f = familyOf (type);
        if (f == FamSpectral) return specLat;
        if (f == FamClean) return 0;
        if (isCycle (type) || type == ModPD) return cycle.latency();
        return osLat[(size_t) osIdx] + (type == ModFM ? modLat : 0);
    }
    // what the carrier is this chunk: its frequency (before the slice's RATIO), its shape, or the sidechain's sound
    struct Carrier { double hz = 110.0; int shape = CarSine; const float* side = nullptr; float sideNorm = 1.0f; bool tracked = false; };

    // x: the slice's signal (2 x n), processed in place. align: extra delay so all slices come out together
    void process (float* const* x, int n, const SliceSettings& s, int osIdx, int align, bool filterHere, bool filterPost, const Carrier& car, const float* curve = nullptr)
    {
        const int type = juce::jlimit (0, kTypes - 1, s.type), fam = familyOf (type);
        // a new type starts from a clean state: the stateful types share their memory fields, and one type's
        // leftovers (an envelope, a held sample, the tape's wear) are nonsense to the next
        if (type != lastType)
        {
            if (lastType >= 0) { for (auto& c : circ) c = CircState {}; cycle.reset(); gLast = -1.0f; dLast = -1.0f; devNow = -1.0; }
            lastType = type;
        }
        const int lat = latencyFor (type, osIdx);
        for (int c = 0; c < 2; ++c) { cleanDelay[(size_t) c].setLength (lat); alignDelay[(size_t) c].setLength (align); }

        // the clean slice, delayed like the processed one (for MIX)
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) clean.setSample (c, i, x[c][i]);
        if (filterHere && ! filterPost) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = filter.process (c, x[c][i]);

        // the input's energy without its DC (the curve's output loses its DC too, so the two compare fairly:
        // a half wave in POLARITY carries a lot of DC)
        float sumIn = 0, sumOut = 0;
        {
            const float k = 1.0f - std::exp (-2.0f * 3.14159265f * 6.0f / (float) fs);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { inDc[(size_t) c] += k * (x[c][i] - inDc[(size_t) c]); const float v = x[c][i] - inDc[(size_t) c]; sumIn += v * v; }
        }

        if (isCycle (type))
        {
            cycle.process (x, n, type, juce::jlimit (0.0f, 1.0f, s.driveDb / 36.0f), s.character);
        }
        else if (type == ModPD)
        {
            const double fc = car.hz * modRatio (s.character);
            cycle.processPD (x, n, juce::jlimit (0.0f, 1.0f, s.driveDb / 36.0f), fc, car.shape, car.side, car.sideNorm, car.tracked ? (double) modRatio (s.character) : 0.0);
        }
        else if (fam == FamSpectral)
        {
            sh::Settings st;
            st.mode = type - Harmonics; st.drive = juce::jlimit (0.0f, 1.0f, s.driveDb / 36.0f); st.character = s.character;
            st.tone = 0.0f; st.tonal = 1.0f; st.noise = 0.7f; st.transient = 0.4f; st.dynamic = 0.5f;
            st.gainDb = 0.0f; st.mix = 1.0f; st.quality = 1; st.stereo = sh::Stereo; st.clip = sh::ClipOff;
            spectral.setSettings (st);
            spectral.process (x[0], x[1], n);
        }
        else if (fam != FamClean)
        {
            ensureRate (osIdx);
            const float g = juce::Decibels::decibelsToGain (s.driveDb);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) work.setSample (c, i, x[c][i]);
            juce::dsp::AudioBlock<float> blk (work.getArrayOfWritePointers(), 2, (size_t) n);
            auto& o = *os[(size_t) osIdx];
            auto up = o.processSamplesUp (blk);
            const int un = (int) up.getNumSamples();
            const float b = 0.5f * s.bias, ch = s.character;
            // DRIVE glides from the last chunk's value, so an LFO on it does not click
            const float g0 = gLast < 0.0f ? g : gLast; gLast = g;
            const float gInc = (g - g0) / (float) std::max (1, un);
            // what the bias alone would put out: taken away again, so the bias changes the shape, not the DC
            auto drawn = [curve, ch] (float u)
            {
                if (curve == nullptr) return std::tanh (u);
                auto look = [curve] (float p) { const float q = juce::jlimit (0.0f, 1.0f, p) * (float) ModState::kCurve; const int i0 = std::min ((int) q, ModState::kCurve - 1); return curve[i0] + (curve[i0 + 1] - curve[i0]) * (q - (float) i0); };
                const float uc = juce::jlimit (-1.0f, 1.0f, u);
                const float asym = look (0.5f * (uc + 1.0f));
                const float mir = (uc < 0 ? -1.0f : 1.0f) * look (0.5f + 0.5f * std::abs (uc));
                return asym + (mir - asym) * ch;
            };
            const float off = fam == FamAnalog ? curves::analog (type, b) : (type == Bits || fam == FamMod) ? 0.0f : type == Draw ? drawn (b) : curves::shape (type, b, ch);
            // MOD: the carrier for this chunk, at the oversampled rate (shared by both sides)
            const int osF = osFactor (osIdx);
            const double osRate = fs * osF;
            const double fc = juce::jlimit (1.0, osRate * 0.45, car.hz * modRatio (ch));
            const float depth1 = juce::jlimit (0.0f, 1.0f, s.driveDb / 36.0f);
            const float depth0 = dLast < 0.0f ? depth1 : dLast; dLast = depth1;
            const int L = modLat * osF;                                        // the FM / PD centre delay
            const double devTarget = std::min ((double) L - 2.0, 0.25 / fc * osRate);   // a quarter of the carrier's period (at most the centre)
            // the swing glides (20 ms): it follows the carrier's pitch, and a new note would otherwise move the read
            // point hundreds of samples in one step, a click
            if (devNow < 0.0) devNow = devTarget;
            const double devK = 1.0 - std::exp (-1.0 / (0.02 * osRate));
            if (fam == FamMod)
            {
                const double inc = fc / osRate;
                for (int i = 0; i < un; ++i)
                {
                    float cv;
                    if (car.side != nullptr)
                    {
                        const float pos = (float) i / (float) osF; const int i0 = (int) pos; const float fr = pos - (float) i0;
                        const float a = car.side[i0], bb = car.side[std::min (i0 + 1, n - 1)];
                        cv = juce::jlimit (-1.5f, 1.5f, (a + (bb - a) * fr) / car.sideNorm);
                    }
                    else
                    {
                        const double ph = carPh;
                        switch (car.shape)
                        {
                            case CarTri: cv = (float) (1.0 - 4.0 * std::abs (ph - 0.5)); break;
                            case CarSaw: cv = (float) (2.0 * ph - 1.0 - polyBlep (ph, inc)); break;
                            case CarSquare: cv = (float) ((ph < 0.5 ? 1.0 : -1.0) + polyBlep (ph, inc) - polyBlep (std::fmod (ph + 0.5, 1.0), inc)); break;
                            default: cv = (float) std::sin (2.0 * kPi * ph); break;
                        }
                        carPh += inc; if (carPh >= 1.0) carPh -= 1.0;
                    }
                    carBuf[(size_t) i] = cv;
                }
            }
            const BlockCoefs bc = blockCoefs (type, ch, osIdx);
            if (fam == FamAnalog)
            {
                // CHARACTER: pre-emphasis into the circuit and the same taken back out: darker (left) or brighter (right) distortion
                const double tiltDb = (ch - 0.5) * 18.0;
                if (std::abs (tiltDb - emphFor) > 0.01) { emphFor = tiltDb; for (int c = 0; c < 2; ++c) { emph[(size_t) c * 2].shelf (true, fs * osFactor (osIdx), 1500.0, tiltDb); emph[(size_t) c * 2 + 1].shelf (true, fs * osFactor (osIdx), 1500.0, -tiltDb); } }
            }
            for (int c = 0; c < 2; ++c)
            {
                float* d = up.getChannelPointer ((size_t) c);
                auto& C = circ[(size_t) c];
                float gi = g0;
                for (int i = 0; i < un; ++i)
                {
                    gi += gInc;
                    const float g = gi;
                    float v = d[i], y;
                    if (fam == FamAnalog)
                    {
                        if (std::abs (emphFor) > 0.01) v = (float) emph[(size_t) c * 2].process (v);
                        y = analogStep (C, type, v * g + b) - off;
                        if (std::abs (emphFor) > 0.01) y = (float) emph[(size_t) c * 2 + 1].process (y);
                    }
                    else if (type == Bits)
                    {
                        // sample-and-hold at a lower rate (DRIVE), then fewer bits (CHARACTER)
                        const double hold = std::exp2 (6.0 * juce::jlimit (0.0, 1.0, s.driveDb / 36.0)) * osFactor (osIdx);
                        if ((C.phase += 1.0) >= hold) { C.phase -= hold; C.held = v; }
                        y = ch > 0.001f ? curves::shape (Bits, C.held, ch) : C.held;
                    }
                    else if (type == Draw) y = drawn (v * g + b) - off;
                    else if (fam == FamMod)
                    {
                        const float dpt = depth0 + (depth1 - depth0) * (float) (i + 1) / (float) un;
                        const float cv = carBuf[(size_t) i];
                        if (type == ModAM) y = v * (1.0f + dpt * cv) / (1.0f + dpt);
                        else if (type == ModRM) y = v * ((1.0f - dpt) + dpt * cv);
                        else
                        {
                            // FM / PD: the sound read from a short delay that the carrier (FM) or the sound itself (PD) moves
                            auto& fb = fmBuf[(size_t) c];
                            const int N = (int) fb.size();
                            fb[(size_t) fmPos[(size_t) c]] = v;
                            const float mvr = type == ModFM ? cv : std::tanh (3.0f * v) * (0.6f + 0.4f * cv);
                            if (c == 0) devNow += (devTarget - devNow) * devK;
                            const double dl = (double) L + devNow * dpt * mvr;
                            double rp = fmPos[(size_t) c] - dl; while (rp < 0) rp += N;
                            const int i0 = (int) rp; const float fr = (float) (rp - i0);
                            y = fb[(size_t) i0] + (fb[(size_t) ((i0 + 1) % N)] - fb[(size_t) i0]) * fr;
                            fmPos[(size_t) c] = (fmPos[(size_t) c] + 1) % N;
                        }
                    }
                    else if (hasState (type)) y = shapeStep (C, type, v, v * g + b, ch, bc) - off;
                    else y = curves::shape (type, v * g + b, ch) - off;
                    // DC from bias and lopsided curves (the MOD types make none, and stay phase-true in the lows)
                    if (fam != FamMod) { C.dcs += dcCoef * (y - C.dcs); y -= (float) C.dcs; }
                    d[i] = y;
                }
            }
            o.processSamplesDown (blk);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = work.getSample (c, i);
        }
        if (filterHere && filterPost) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = filter.process (c, x[c][i]);

        // auto level: the slice comes out about as loud as it went in, so DRIVE changes the colour, not the volume
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) sumOut += x[c][i] * x[c][i];
        // the input's energy is compared at the moment it comes out (the slice's latency later), so a kick does not
        // make the level dip and recover
        eRing[(size_t) eHead] = sumIn / (float) std::max (1, n); eHead = (eHead + 1) % (int) eRing.size();
        const int back = juce::jlimit (0, (int) eRing.size() - 1, (int) std::lround ((double) lat / std::max (1, n)));
        const float inNow = eRing[(size_t) ((eHead - 1 - back + 2 * (int) eRing.size()) % (int) eRing.size())];
        if (fam != FamClean && fam != FamSpectral)
        {
            const float k = 1.0f - std::exp (-(float) n / (0.25f * (float) fs));
            msIn += k * (inNow - msIn); msOut += k * (sumOut / (float) n - msOut);
            if (msIn > 1e-10f && msOut > 1e-10f) autoG = juce::jlimit (0.06f, 4.0f, std::sqrt (msIn / msOut));
        }
        else autoG = 1.0f;
        const float lvl = juce::Decibels::decibelsToGain (s.levelDb) * autoG;
        const float gStep = (lvl - gNow) / (float) std::max (1, n);
        for (int i = 0; i < n; ++i)
        {
            gNow += gStep;
            for (int c = 0; c < 2; ++c)
            {
                const float dryS = cleanDelay[(size_t) c].process (clean.getSample (c, i));
                const float wet = x[c][i] * gNow;
                const float lvlDry = juce::Decibels::decibelsToGain (s.levelDb);
                x[c][i] = alignDelay[(size_t) c].process (lvlDry * dryS + s.mix * (wet - lvlDry * dryS));
            }
        }
    }
    MorphFilter filter;           // used when the FILTER sits on this slice

private:
    struct CircState
    {
        float env = 0; unsigned tick = 0; double al = 0, lpz = 0, ironZ = 0, germZ = 0, dcs = 0; double phase = 0; float held = 0;
        // the SHAPE types with memory
        float env2 = 0, slewY = 0, hold = 0, lp = 0, wowPh = 0; int holdLeft = 0; uint32_t rng = 0x9e3779b9u; double ic1 = 0, ic2 = 0;
        int wpos = 0; std::array<float, 4096> wbuf {};
    };
    void ensureRate (int osIdx)
    {
        if (rate_ == osIdx + 1) return;
        rate_ = osIdx + 1;
        const double r = fs * osFactor (osIdx);
        envA = (float) std::exp (-1.0 / (0.001 * r)); envR = (float) std::exp (-1.0 / (0.080 * r));
        ironA = std::exp (-2 * kPi * 140.0 / r); germA = std::exp (-2 * kPi * 15000.0 / r);
        dcCoef = 1.0 - std::exp (-2 * kPi * 6.0 / r);
        rateHz = r; emphFor = 1e9;
        { const double gg = std::tan (kPi * 1000.0 / r); svfK = 1.0 / 0.7; svfA1 = 1.0 / (1.0 + gg * (gg + svfK)); svfA2 = gg * svfA1; svfA3 = gg * svfA2; }
    }
    // per block: the time constants the SHAPE types with memory need (at the oversampled rate)
    struct BlockCoefs { float att = 0, rel = 0, slewStep = 0, dropP = 0, dropLen = 0, lpA = 0, wowInc = 0, wowDepth = 0; };
    BlockCoefs blockCoefs (int type, float ch, int osIdx) const
    {
        BlockCoefs k;
        if (! hasState (type)) return k;
        const double r = fs * osFactor (osIdx);
        auto coef = [r] (double sec) { return (float) std::exp (-1.0 / (sec * r)); };
        switch (type)
        {
            case GateFuzz: case ExpandFuzz: k.att = coef (0.002); k.rel = coef (0.060); break;
            case BiasDrift: k.att = coef (0.005); k.rel = coef (0.1 + 0.4 * ch); break;
            case Sag: k.att = coef (0.005); k.rel = coef (0.05 + 0.55 * ch); break;
            case OpAmp: k.slewStep = (float) (2.0 * kPi * (20000.0 * std::pow (0.1, ch)) / r); break;
            case Slew: k.slewStep = (float) (4.0 * (20000.0 * std::pow (300.0 / 20000.0, ch)) / r); break;
            case Dropout: k.dropP = (float) (ch * 40.0 / r); k.dropLen = (float) (0.02 * r); break;
            case Cassette:
                k.att = coef (0.004); k.rel = coef (0.15);
                k.lpA = (float) std::exp (-2.0 * kPi * (9000.0 - 4000.0 * ch) / r);
                k.wowInc = (float) (0.7 / r); k.wowDepth = (float) (0.00025 * ch * r);
                break;
            default: break;
        }
        return k;
    }
    // the SHAPE types with memory: v = the slice before DRIVE, x = after DRIVE and BIAS, s = CHARACTER
    float shapeStep (CircState& C, int type, float v, float x, float s, const BlockCoefs& k)
    {
        auto follow = [&] (float& e, float a) { e = a > e ? a + k.att * (e - a) : a + k.rel * (e - a); };
        switch (type)
        {
            case GateFuzz:
            {
                // starved: quiet parts sputter and gate, loud parts fuzz
                follow (C.env2, std::abs (v));
                const float thr = 0.01f + 0.15f * s;
                const float gate = juce::jlimit (0.0f, 1.0f, (C.env2 - thr) / thr);
                const float starve = (1.0f - gate) * 0.5f * s;
                const float u = x + starve;
                const float y = u >= 0.0f ? std::tanh (2.5f * u) : -0.7f * std::tanh (-1.2f * u);
                return y * (0.1f + 0.9f * gate);
            }
            case WallFuzz:
            {
                // two clipping stages, the mids scooped between them (a band-pass at 1 kHz taken away)
                const float a = std::tanh (3.0f * x);
                const double v3 = a - C.ic2, v1 = svfA1 * C.ic1 + svfA2 * v3, v2 = C.ic2 + svfA2 * C.ic1 + svfA3 * v3;
                C.ic1 = 2 * v1 - C.ic1; C.ic2 = 2 * v2 - C.ic2;
                const float bp = (float) (v1 * svfK);
                return std::tanh (3.0f * (a - (0.3f + 0.7f * s) * bp));
            }
            case OpAmp:
            {
                // the output can only move so fast (SLEW), then it hits the rails (a little off centre)
                const float target = 1.6f * x + 0.05f;
                C.slewY += juce::jlimit (-k.slewStep, k.slewStep, target - C.slewY);
                return juce::jlimit (-0.9f, 1.0f, C.slewY);
            }
            case Slew:
            {
                C.slewY += juce::jlimit (-k.slewStep, k.slewStep, x - C.slewY);
                return std::tanh (C.slewY);
            }
            case Dropout:
            {
                if (C.holdLeft > 0) { --C.holdLeft; return std::tanh (C.hold); }
                C.rng = C.rng * 1664525u + 1013904223u;
                if ((float) (C.rng >> 8) * (1.0f / 16777216.0f) < k.dropP)
                {
                    C.rng = C.rng * 1664525u + 1013904223u;
                    C.holdLeft = (int) (k.dropLen * (0.05f + 0.95f * (float) (C.rng >> 8) * (1.0f / 16777216.0f)));
                    C.hold = x;
                }
                return std::tanh (x);
            }
            case BiasDrift:
            {
                // loud parts push the bias over: they sag lopsided, like a starving supply
                follow (C.env2, std::abs (v));
                const float be = std::min (1.5f, C.env2 * (1.0f + 3.0f * s));
                return std::tanh (x + be) - std::tanh (be);
            }
            case Sag:
            {
                follow (C.env2, std::abs (x));
                return std::tanh (x / (1.0f + 2.0f * C.env2)) * (1.0f + 0.5f * C.env2);
            }
            case ExpandFuzz:
            {
                // quiet = clean, loud = fuzz
                follow (C.env2, std::abs (v));
                const float thr = 0.03f + 0.3f * s;
                const float a = juce::jlimit (0.0f, 1.0f, (C.env2 - 0.5f * thr) / (1.5f * thr));
                const float m = a * a * (3.0f - 2.0f * a);
                return (1.0f - m) * v + m * std::tanh (4.0f * x);
            }
            case Cassette:
            {
                // squeezed, saturated, the top worn off, and a slow wobble
                follow (C.env2, std::abs (x));
                const float comp = 1.0f / (1.0f + 0.6f * C.env2);
                float y = std::tanh (1.2f * x * comp) / 1.2f;
                C.lp = y + k.lpA * (C.lp - y); y = C.lp;
                const int N = (int) C.wbuf.size();
                C.wbuf[(size_t) C.wpos] = y;
                C.wowPh += k.wowInc; if (C.wowPh >= 1.0f) C.wowPh -= 1.0f;
                const float d = k.wowDepth * (1.0f + std::sin (6.2831853f * C.wowPh) + 0.15f * std::sin (6.2831853f * 11.0f * C.wowPh));
                float rp = (float) C.wpos - std::min (d, (float) N - 3.0f); if (rp < 0) rp += (float) N;
                const int i0 = (int) rp; const float fr = rp - (float) i0;
                const float out = C.wbuf[(size_t) i0] * (1.0f - fr) + C.wbuf[(size_t) ((i0 + 1) % N)] * fr;
                C.wpos = (C.wpos + 1) % N;
                return out;
            }
            default: return curves::shape (type, x, s);
        }
    }

    // FEVER's circuits, with their memory
    float analogStep (CircState& C, int type, float x)
    {
        const float a = std::abs (x);
        C.env = a > C.env ? a + envA * (C.env - a) : a + envR * (C.env - a);
        switch (type)
        {
            case Tape:
            {
                if ((C.tick++ & 15u) == 0)   // the tape's top end closes as it gets hot (updated every 16 samples)
                {
                    const float hot = juce::jlimit (0.0f, 1.0f, (C.env - 0.4f) * 0.6f);
                    const double open = std::min (rateHz * 0.45, 60000.0), fc = open - (open - 9000.0) * hot;
                    C.al = std::exp (-2 * kPi * fc / rateHz);
                }
                const float y = curves::analog (Tape, x);
                C.lpz = y + C.al * (C.lpz - y);
                return (float) C.lpz;
            }
            case Iron:
            {
                C.ironZ = x + ironA * (C.ironZ - x);
                const float l = (float) C.ironZ;
                return curves::analog (Iron, x + 0.8f * l) - 0.8f * curves::analog (Iron, l);
            }
            case Germ: { const float y = curves::analog (Germ, x); C.germZ = y + germA * (C.germZ - y); return (float) C.germZ; }
            case Triode: return curves::analog (Triode, x, 0.3f + 0.35f * std::min (C.env, 2.0f) * 0.5f);
            default: return curves::analog (type, x);
        }
    }

    double fs = 48000, rateHz = 96000, ironA = 0.99, germA = 0.1, dcCoef = 0.0001, emphFor = 1e9;
    double svfK = 1.4, svfA1 = 0, svfA2 = 0, svfA3 = 0;
    int block = 64, rate_ = 0, lastType = -1, specLat = 1024;
    float envA = 0.99f, envR = 0.999f;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, kOsChoices> os;
    std::array<int, kOsChoices> osLat {};
    sh::Engine spectral;
    CycleWarp cycle;
    std::array<CircState, 2> circ;
    std::array<Biquad, 4> emph;
    std::array<double, 2> dc {};
    std::array<Delay, 2> cleanDelay, alignDelay;
    juce::AudioBuffer<float> work, clean;
    float msIn = 1e-6f, msOut = 1e-6f, autoG = 1.0f, gNow = 1.0f, gLast = -1.0f, dLast = -1.0f;
    // MOD
    static double polyBlep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    int modLat = 384; double carPh = 0, devNow = -1.0;
    std::array<float, 64> eRing {}; int eHead = 0;
    std::array<float, 2> inDc {};
    std::array<std::vector<float>, 2> fmBuf; std::array<int, 2> fmPos {};
    std::vector<float> carBuf;
};

// ---------------------------------------------------------------- TEXTURE: tone / noise / transients, by spectral masks that add up to 1
// HITS: a gate in time on the input itself (a fast against a slow envelope, with 1 ms look-ahead), like a transient
// designer: a hit is the sound, faded in and out, so it can never ring metallic. TONE / NOISE share what the gate
// leaves, by median filtering: a bin is TONE when it is steady over time (the median of its last frames), NOISE
// otherwise. Soft masks, smoothed over time and frequency. Everything adds back up to the input exactly.
class TextureSplit
{
public:
    void prepare (double rate)
    {
        fs = rate; scale = 1; while (fs / scale > 60000.0 && scale < 8) scale *= 2;
        n = 1024 * scale; hop = n / 8; bins = n / 2 + 1;
        fft = std::make_unique<juce::dsp::FFT> ((int) std::lround (std::log2 ((double) n)));
        win.resize ((size_t) n); for (int i = 0; i < n; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (2 * kPi * i / n));
        double ws = 0; for (int i = 0; i < n; ++i) ws += win[(size_t) i] * win[(size_t) i];
        olaNorm = (float) (hop / ws);   // sqrt-Hann in and out, 87.5 % overlap
        for (auto& c : ch)
        {
            c.ring.assign ((size_t) n, 0.0f); c.frame.assign ((size_t) n * 2, 0.0f);
            for (auto& a : c.acc) a.assign ((size_t) n, 0.0f);
            for (auto& o : c.out) o.assign ((size_t) n * 2, 0.0f);
        }
        hist.assign ((size_t) (kHist * bins), 0.0f); histPos = 0;
        both.assign ((size_t) bins, 0.0f); harm.assign ((size_t) bins, 0.0f); perc.assign ((size_t) bins, 0.0f); tmp.assign ((size_t) bins, 0.0f);
        for (auto& m : mask) m.assign ((size_t) bins, 0.0f);
        for (auto& m : sm) m.assign ((size_t) bins, 0.0f);
        std::fill (mask[1].begin(), mask[1].end(), 1.0f); std::fill (sm[1].begin(), sm[1].end(), 1.0f);
        vHalf = 8 * scale; hitSmooth = 4 * scale;
        gateRing.assign ((size_t) n, 0.0f);
        look = (int) std::lround (0.001 * fs);
        eFastA = (float) std::exp (-1.0 / (0.0002 * fs)); eFastR = (float) std::exp (-1.0 / (0.012 * fs));
        eSlowA = (float) std::exp (-1.0 / (0.012 * fs)); eSlowR = (float) std::exp (-1.0 / (0.080 * fs));
        gHold = (float) std::exp (-1.0 / (0.010 * fs)); gAtt = (float) (1.0 - std::exp (-1.0 / (0.0006 * fs)));
        eFast = eSlow = gNow = gSm = 0.0f; hitE = allE = 0;
        pos = 0; hc = 0;
    }
    int latency() const { return n; }
    // in: 2 channels; out[s][c] for 3 slices (2 slices: tone and the rest)
    // out: TONE and NOISE as the spectral split gives them, HITS = the whole sound (all three NOT gated);
    // gate: per sample, how open the hit gate is (the engine weights the slices' outputs with it). With 2 slices the
    // second is "the rest": NOISE plus the tone the gate lets through, so TONE x (1 - gate) + REST adds up again
    void process (const float* const* in, float* const* const* out, int num, int numSlices, float* gate)
    {
        for (int i = 0; i < num; ++i)
        {
            // the hit gate, on the input now; used n - look samples later (look-ahead: it opens just before the attack)
            {
                const float a = std::max (std::abs (in[0][i]), std::abs (in[1][i]));
                eFast = a > eFast ? a + eFastA * (eFast - a) : a + eFastR * (eFast - a);
                eSlow = a > eSlow ? a + eSlowA * (eSlow - a) : a + eSlowR * (eSlow - a);
                // how far the fast envelope jumps over the slow one: 1.4x starts a hit, 3x is a full one
                const float ratio = eFast / (eSlow + 1.0e-6f);
                const float g = eFast > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, (ratio - 1.4f) / 1.6f) : 0.0f;
                gNow = std::max (g, gNow * gHold);                 // held, then falls in about 10 ms
                gSm += (gNow - gSm) * gAtt;                        // and never steps
                gateRing[(size_t) ((pos + n - look) % n)] = gSm;
            }
            const float gt = gateRing[(size_t) pos];
            for (int c = 0; c < 2; ++c)
            {
                auto& C = ch[(size_t) c];
                const float xd = C.ring[(size_t) pos];             // the input from n samples ago (what comes out now)
                C.ring[(size_t) pos] = in[c][i];
                const float t = C.acc[0][(size_t) pos], z = C.acc[1][(size_t) pos];
                out[0][c][i] = t;
                out[1][c][i] = z;
                out[2][c][i] = xd;
                hitE += (double) (gt * xd) * (gt * xd); allE += (double) xd * xd;
                for (int s = 0; s < 3; ++s) C.acc[(size_t) s][(size_t) pos] = 0.0f;
            }
            if (numSlices == 2) for (int c = 0; c < 2; ++c) { out[1][c][i] = out[2][c][i] - (1.0f - gt) * out[0][c][i]; out[2][c][i] = 0; }
            gate[i] = gt;
            pos = (pos + 1) % n;
            if (++hc >= hop) { hc = 0; frame(); }
        }
    }
    float toneShare = 0, noiseShare = 0, hitShare = 0;   // what the last frame held (for the display)

private:
    static constexpr int kHist = 13;      // frames of history for the TONE median (about 35 ms at 48 kHz)
    void frame()
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& C = ch[(size_t) c];
            for (int i = 0; i < n; ++i) C.frame[(size_t) i] = C.ring[(size_t) ((pos + i) % n)] * win[(size_t) i];
            std::fill (C.frame.begin() + n, C.frame.end(), 0.0f);
            fft->performRealOnlyForwardTransform (C.frame.data(), true);
        }
        // both channels together (the image stays put)
        for (int k = 0; k < bins; ++k)
        {
            float m = 0;
            for (int c = 0; c < 2; ++c) { const float re = ch[(size_t) c].frame[(size_t) 2 * k], im = ch[(size_t) c].frame[(size_t) 2 * k + 1]; m = std::max (m, re * re + im * im); }
            both[(size_t) k] = std::sqrt (m);
        }
        // TONE: the median of each bin over its last frames (steady = tonal)
        std::copy (both.begin(), both.end(), hist.begin() + (ptrdiff_t) histPos * bins);
        histPos = (histPos + 1) % kHist;
        {
            std::array<float, kHist> v {};
            for (int k = 0; k < bins; ++k)
            {
                for (int h = 0; h < kHist; ++h) v[(size_t) h] = hist[(size_t) (h * bins + k)];
                std::nth_element (v.begin(), v.begin() + kHist / 2, v.end());
                harm[(size_t) k] = std::min (v[(size_t) kHist / 2], both[(size_t) k]);
            }
        }
        // HITS: the median across frequency now (broadband = a hit), against the bin's own recent level
        {
            std::vector<float> w ((size_t) (2 * vHalf + 1));
            for (int k = 0; k < bins; ++k)
            {
                const int a = std::max (0, k - vHalf), b = std::min (bins - 1, k + vHalf), len = b - a + 1;
                std::copy (both.begin() + a, both.begin() + b + 1, w.begin());
                std::nth_element (w.begin(), w.begin() + len / 2, w.begin() + len);
                perc[(size_t) k] = std::min (w[(size_t) len / 2], both[(size_t) k]);
            }
        }
        // TONE: clearly steady (separation factor 2 against the spectrum around it), smoothed; NOISE: the rest
        constexpr float beta2 = 4.0f;
        float eT = 0, eN = 0;
        for (int k = 0; k < bins; ++k)
        {
            const float H = harm[(size_t) k] * harm[(size_t) k], P = perc[(size_t) k] * perc[(size_t) k];
            float t = H / (H + beta2 * P + 1e-20f);
            // tone needs a peak that stands out a little from its neighbours, or noise floors read as "steady" too
            const float flat = perc[(size_t) k] > 1e-12f ? harm[(size_t) k] / (perc[(size_t) k] * 2.0f) : 0.0f;
            t *= juce::jlimit (0.0f, 1.0f, flat * flat);
            auto& T = sm[0][(size_t) k];
            T += (t - T) * 0.45f;                                 // glides over about 15 ms
        }
        for (int k = 0; k < bins; ++k)
        {
            const int a2 = std::max (0, k - 1), b2 = std::min (bins - 1, k + 1);
            float t = 0; for (int j = a2; j <= b2; ++j) t += sm[0][(size_t) j];
            t = juce::jlimit (0.0f, 1.0f, t / (float) (b2 - a2 + 1));
            mask[0][(size_t) k] = t; mask[1][(size_t) k] = 1.0f - t; mask[2][(size_t) k] = 0.0f;
            const float e = both[(size_t) k] * both[(size_t) k];
            eT += e * t; eN += e * (1.0f - t);
        }
        {
            const float h = allE > 1e-12 ? (float) (hitE / allE) : 0.0f; hitE = allE = 0;
            const float et = eT + eN + 1e-12f;
            hitShare = h; toneShare = (1.0f - h) * eT / et; noiseShare = (1.0f - h) * eN / et;
        }
        for (int c = 0; c < 2; ++c)
        {
            auto& C = ch[(size_t) c];
            for (int s = 0; s < 2; ++s)
            {
                auto& o = C.out[(size_t) s];
                for (int k = 0; k < bins; ++k) { o[(size_t) 2 * k] = C.frame[(size_t) 2 * k] * mask[(size_t) s][(size_t) k]; o[(size_t) 2 * k + 1] = C.frame[(size_t) 2 * k + 1] * mask[(size_t) s][(size_t) k]; }
                fft->performRealOnlyInverseTransform (o.data());
                for (int i = 0; i < n; ++i) C.acc[(size_t) s][(size_t) ((pos + i) % n)] += o[(size_t) i] * win[(size_t) i] * olaNorm;
            }
        }
    }
    // a moving sum over +-vHalf bins (the "band" a hit is judged on)
    void bandSum (const std::vector<float>& x, std::vector<float>& out)
    {
        out.resize ((size_t) bins);
        double acc = 0; const int h = vHalf;
        for (int k = 0; k <= std::min (h, bins - 1); ++k) acc += x[(size_t) k];
        for (int k = 0; k < bins; ++k)
        {
            out[(size_t) k] = (float) acc;
            if (k + h + 1 < bins) acc += x[(size_t) (k + h + 1)];
            if (k - h >= 0) acc -= x[(size_t) (k - h)];
        }
    }
    std::vector<float> sumBoth, sumHarm, sumPerc; int hitSmooth = 4;
    std::vector<float> gateRing; int look = 48;
    float eFast = 0, eSlow = 0, eFastA = 0, eFastR = 0, eSlowA = 0, eSlowR = 0, gNow = 0, gSm = 0, gHold = 0, gAtt = 0;
    double hitE = 0, allE = 0;
    struct Chan { std::vector<float> ring, frame; std::array<std::vector<float>, 3> acc, out; };
    double fs = 48000; int n = 1024, hop = 128, bins = 513, pos = 0, hc = 0, scale = 1, vHalf = 8, histPos = 0; float olaNorm = 1;
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> win, hist, both, harm, perc, tmp;
    std::array<std::vector<float>, 3> mask, sm; std::array<Chan, 2> ch;
};

// ---------------------------------------------------------------- hit detector (TIME slices, MOVE from HITS)
struct HitDetector
{
    void prepare (double fs)
    {
        aF = (float) std::exp (-1.0 / (0.0005 * fs)); rF = (float) std::exp (-1.0 / (0.030 * fs));
        aS = (float) std::exp (-1.0 / (0.015 * fs)); rS = (float) std::exp (-1.0 / (0.200 * fs));
        refractory = (int) (0.060 * fs); fast = slow = 0; since = 1 << 30; hold = 0;
    }
    // true on the sample a hit starts
    inline bool step (float a)
    {
        fast = a > fast ? a + aF * (fast - a) : a + rF * (fast - a);
        slow = a > slow ? a + aS * (slow - a) : a + rS * (slow - a);
        ++since; if (hold > 0) --hold;
        if (hold == 0 && fast > 0.003f && fast > slow * 1.7f) { since = 0; hold = refractory; return true; }
        return false;
    }
    float fast = 0, slow = 0, aF = 0, rF = 0, aS = 0, rS = 0; int since = 1 << 30, hold = 0, refractory = 2880;
};

// ---------------------------------------------------------------- the resonator: tuned feedback (a string, excited by the sound)
class Resonator
{
public:
    void prepare (double rate) { fs = rate; for (auto& c : ch) { c.buf.assign ((size_t) (fs / 20.0) + 8, 0.0f); c.pos = 0; c.lp = 0; c.dc = 0; } }
    void reset() { for (auto& c : ch) { std::fill (c.buf.begin(), c.buf.end(), 0.0f); c.lp = 0; c.dc = 0; } }
    void set (double hz, double decayMs, double tone)
    {
        f0 = juce::jlimit (25.0, 2000.0, hz);
        delay = juce::jlimit (2.0, (double) ch[0].buf.size() - 4, fs / f0);
        g = std::pow (10.0, -3.0 * (1.0 / f0) / std::max (0.02, decayMs * 0.001));
        lpA = std::exp (-2 * kPi * juce::jlimit (200.0, 18000.0, 3000.0 * std::pow (4.0, tone)) / fs);
    }
    // x in, the ring out; through = the filter the loop runs through (or null)
    inline float process (int c, float x, MorphFilter* through, float amount = 1.0f)
    {
        auto& C = ch[(size_t) c];
        const int n = (int) C.buf.size();
        double rp = C.pos - delay; while (rp < 0) rp += n;
        const int i0 = (int) rp; const double fr = rp - i0;
        double d = C.buf[(size_t) i0] * (1 - fr) + C.buf[(size_t) ((i0 + 1) % n)] * fr;
        C.lp = d + lpA * (C.lp - d);
        double fbk = C.lp;
        // through the filter: as much as the FILTER's MIX (a blend of two gains under 1 stays under 1)
        if (through != nullptr) fbk += amount * (through->process (c, (float) fbk) * through->loopGain() - fbk);
        C.dc += 0.0005 * (fbk - C.dc); fbk -= C.dc;
        const double v = std::tanh (x * 0.5 + g * fbk);
        C.buf[(size_t) C.pos] = (float) v;
        C.pos = (C.pos + 1) % n;
        return (float) d;
    }
    double freq() const { return f0; }
private:
    struct Chan { std::vector<float> buf; int pos = 0; double lp = 0, dc = 0; };
    double fs = 48000, f0 = 110, delay = 436, g = 0.9, lpA = 0.5;
    std::array<Chan, 2> ch;
};

// ---------------------------------------------------------------- display data the editor reads
struct Columns
{
    static constexpr int kN = 400;                      // 400 columns of 2.5 ms = 1 s
    std::array<std::atomic<float>, kN> inMax, outMax, outMin, s0, s1, s2;
    std::array<std::atomic<int>, kN> hit;
    std::atomic<int> write { 0 };
    Columns() { for (int i = 0; i < kN; ++i) { inMax[(size_t) i] = 0; outMax[(size_t) i] = 0; outMin[(size_t) i] = 0; s0[(size_t) i] = 0; s1[(size_t) i] = 0; s2[(size_t) i] = 0; hit[(size_t) i] = 0; } }
};

// ---------------------------------------------------------------- the engine
class Engine
{
public:
    static constexpr int kChunk = 64;

    void prepare (double rate, int /*maxBlock*/)
    {
        fs = rate;
        for (auto& s : slices) s.prepare (fs, kChunk);
        whole.prepare (fs, kChunk);
        texture.prepare (fs);
        filterAll.prepare (fs); resFilter.prepare (fs);
        resonator.prepare (fs);
        hits.prepare (fs);
        tracker.prepare (fs); sideTracker.prepare (fs);
        for (int i = 0; i < lfo::kLfos; ++i) gens[(size_t) i].rng = 0x9E3779B9u * (uint32_t) (i + 1) + 12345u;
        { const double f[3] = { 120.0, 900.0, 4000.0 }; linK.prepare (fs, 3, f); for (auto& s : linS) s.prepare (linK); linWant.store (false); }
        const int maxLat = std::max (texture.latency(), linK.latency()) + std::max ({ slices[0].latencyFor (Harmonics, 0), slices[0].latencyFor (ModFM, 2), slices[0].latencyFor (CycleBend, 0) }) + 16;
        for (auto& d : dryDelay) d.prepare (maxLat);
        for (auto& d : restDelay) d.prepare (maxLat);
        for (auto& d : splitDelay) d.prepare (maxLat);
        for (int s = 0; s < kMaxSlices; ++s) for (int c = 0; c < 2; ++c) sbuf[(size_t) s].setSize (2, kChunk);
        tbuf.setSize (6, kChunk);
        // TIME: the slice weights wait in a ring as long as the slices take, so they meet the processed sound
        timeW.assign ((size_t) kMaxSlices * 2 * (size_t) (maxLat + kChunk + 8), 0.0f); timeWLen = maxLat + kChunk + 8;
        timeGlide = (float) (1.0 - std::exp (-1.0 / (0.0008 * fs)));
        lastLatency = -1;
        reset();
    }
    void reset()
    {
        for (auto& s : slices) s.reset();
        whole.reset();
        filterAll.reset(); resFilter.reset(); resonator.reset();
        for (auto& c : xo) for (auto& f : c.lp) f.reset();
        for (auto& c : xo) { for (auto& f : c.hp) f.reset(); for (auto& f : c.ap) f.reset(); for (auto& f : c.dryAp) f.reset(); }
        for (auto& b : heatHp) b.reset(); for (auto& b : heatLp) b.reset();
        for (auto& b : tiltLo) b.reset(); for (auto& b : tiltHi) b.reset();
        std::fill (timeW.begin(), timeW.end(), 0.0f); timeWPos = 0; timeNow = { 0.0f, 1.0f, 0.0f, 0.0f };
        for (auto& d : dc) d = 0;
        lmIn = lmOut = 1e-6f; lmG = lmNow = 1.0f; polEnv = 0;
        for (auto& L : lfos) L = LfoState {};
        hitPending = false;
        dynPeak = dynFast = dynSlow = 0;
        glueEnv = -120.0f; glueAvg = 0.0f; glueRedMax = 0.0f; glueLiftMax = 0.0f;
        ott.prepare (fs); eq.reset(); eq.f = { -1, -1, -1, -1 };
        glueAtt = (float) std::exp (-1.0 / (0.010 * fs)); glueRel = (float) std::exp (-1.0 / (0.150 * fs)); glueAvgK = (float) (1.0 - std::exp (-1.0 / (0.6 * fs)));
    }
    void setSettings (const Settings& s) { set = s; }
    const Settings& settings() const { return set; }

    // the latency of the whole thing with the current settings (what the host must be told)
    int latency() const
    {
        int sl = 0;
        for (int i = 0; i < activeSlices(); ++i) sl = std::max (sl, slices[(size_t) i].latencyFor (set.slice[(size_t) i].type, set.os));
        return sl + (set.axis == Texture ? texture.latency() : set.axis == Band && set.linear ? linK.latency() : 0) + wholeLatency (set);
    }
    // LINEAR PHASE with moved crossovers: the message thread designs the filters
    void redesignIfWanted() { if (linWant.exchange (false) && ! linK.redesign()) linWant.store (true);
    }
    int wholeLatency (const Settings& w) const { return w.wholeType >= ModFM && w.wholeType <= ModPD ? whole.latencyFor (w.wholeType, w.os) : 0; }
    int activeSlices() const { return (set.axis == Polarity || set.axis == MidSide) ? 2 : juce::jlimit (set.axis == Band ? 1 : 2, set.axis == Band ? 4 : 3, set.numSlices); }

    // the LFO shapes and routes (owned by the processor, only touched on the audio thread)
    void setMod (const ModState* m) { mod = m; }

    // sl / sr: the sidechain (may be null)
    void process (float* l, float* r, int n, const float* sl = nullptr, const float* sr = nullptr)
    {
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            side = sl != nullptr ? sl + start : nullptr; sideR = sr != nullptr ? sr + start : (sl != nullptr ? sl + start : nullptr);
            run (l + start, r != nullptr ? r + start : nullptr, m, start);
        }
    }

    // read by the editor
    Columns cols;
    std::array<std::atomic<float>, lfo::kLfos> lfoOut {}, lfoPos {};
    std::array<std::atomic<float>, kEnvs> envOut {};
    struct RandShown { std::array<std::atomic<float>, lfo::kMaxSteps * 2 + 2> v {}; std::atomic<int> steps { 8 }, kind { 0 }, serial { 0 }; };
    std::array<RandShown, lfo::kLfos> randShown;
    std::atomic<float> glueReduction { 0 };     // dB, for the meter
    std::atomic<float> glueLift { 0 };          // dB: OTT's largest upward lift
    std::atomic<float> carrierHz { 110 }, trackedHz { 55 }; std::atomic<bool> trackVoiced { false }, sideActive { false };
    std::atomic<float> resHz { 0 }, filterHz { 800 }, textureShares[3] {};
    std::atomic<float> sliceLevel[kMaxSlices] {};
    std::atomic<int> sinceHitMs { 100000 };
    // a short ring of the input and output (mono) for the scope and spectra
    static constexpr int kRing = 8192;
    std::array<float, kRing> ringIn {}, ringOut {};
    std::atomic<int> ringPos { 0 };

private:
    struct XO { std::array<LR4, 3> lp, hp; std::array<AllpassLR4, 3> ap, dryAp; };

    // ---- the LFOs, once per chunk; then every target they move
    void runLfos (Settings& w, int n, int offset)
    {
        const ModState* m = mod;
        const bool trigNow = hitPending || w.midiNotes != lastMidiNotes;
        hitPending = false; lastMidiNotes = w.midiNotes;
        // nothing playing (no sound in, no transport, no notes for a moment): the LFOs hold where they are
        if (trigNow || w.playing || lastPeakMain > 1.0e-4f || (side != nullptr && lastPeakSide > 1.0e-4f)) idleSamples = 0;
        else idleSamples = std::min (idleSamples + n, 1 << 30);
        const bool idle = idleSamples > (int) (0.3 * fs);
        const double ppqNow = w.ppq + (double) offset * w.bpm / 60.0 / fs;
        // envelope followers (on the last chunk's peaks), macros
        for (int e = 0; e < kEnvs; ++e)
        {
            const auto& E = w.env[(size_t) e];
            const float pk = E.side && side != nullptr ? lastPeakSide : lastPeakMain;
            const float att = std::exp (-(float) n / (std::max (0.1f, E.attMs) * 0.001f * (float) fs)), rel = std::exp (-(float) n / (std::max (1.0f, E.relMs) * 0.001f * (float) fs));
            float& ev = envState[(size_t) e];
            ev = pk > ev ? pk + att * (ev - pk) : pk + rel * (ev - pk);
            // -48 .. 0 dB (plus GAIN) becomes 0 .. 1
            const float v = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (ev + 1.0e-6f) + E.gainDb + 48.0f) / 48.0f);
            srcVal[(size_t) (kEnvFirst + e)] = v;
            envOut[(size_t) e].store (v, std::memory_order_relaxed);
        }
        for (int k = 0; k < kMacros; ++k) srcVal[(size_t) (kMacroFirst + k)] = juce::jlimit (0.0f, 1.0f, w.macro[(size_t) k]);
        for (int i = 0; i < lfo::kLfos; ++i)
        {
            const auto& L = w.lfo[(size_t) i];
            auto& st = lfos[(size_t) i];
            const lfo::Shape* shape = m != nullptr ? &m->shapes[(size_t) i] : nullptr;
            const int kind = shape != nullptr ? shape->random : 0, grid = shape != nullptr ? shape->grid : 8;
            if (kind != st.kind || grid != st.grid) { st.kind = kind; st.grid = grid; if (kind != 0) newCycle (i); }
            const double beats = lfo::divisions()[(size_t) juce::jlimit (0, (int) lfo::divisions().size() - 1, L.div)].beats;
            const double cps = L.hz ? (double) L.rateHz : w.bpm / 60.0 / beats;          // cycles per second
            const double step = idle ? 0.0 : cps * n / fs;
            bool wrapped = false;
            if (L.trig == lfo::TrSync && w.havePpq && w.playing)
            {
                // locked to the song: the same place in the bar always gives the same point of the shape
                const double cycles = L.hz ? ppqNow * 60.0 / w.bpm * L.rateHz : ppqNow / beats;
                const double whole = std::floor (cycles);
                wrapped = whole != st.lastWhole; st.lastWhole = whole;
                st.ph = cycles - whole;
            }
            else
            {
                if ((L.trig == lfo::TrRetrig || L.trig == lfo::TrOneShot) && trigNow) { st.ph = 0.0; st.done = false; wrapped = true; }
                else if (L.trig == lfo::TrOneShot)
                {
                    if (! st.done) { st.ph += step; if (st.ph >= 1.0) { st.ph = 1.0; st.done = true; } }
                }
                else { st.ph += step; if (st.ph >= 1.0) { st.ph -= std::floor (st.ph); wrapped = true; } }
            }
            if (wrapped && kind != 0) newCycle (i);
            double x = st.ph + (L.trig == lfo::TrOneShot ? 0.0 : L.phase);
            if (L.trig == lfo::TrOneShot) x = std::min (1.0, x + L.phase * (1.0 - x)); else x -= std::floor (x);
            const float xf = (float) std::min (x, 0.99999);
            float raw = 0.0f;
            if (shape != nullptr) raw = kind != 0 ? gens[(size_t) i].eval (xf) : lfo::evalDrawn (*shape, L.trig == lfo::TrOneShot && st.done ? 1.0f : xf);
            // at least 1.5 ms of glide: a restart (SHARK FALL, EXP FALL on each hit) or a step (gates, random steps)
            // must not jump a cutoff or a drive in one go: that clicks on anything that rings through it (an 808).
            // Still snappy; SMOOTH adds more on top
            const float sm = std::max (0.0015f, L.smoothMs * 0.001f);
            st.out += (raw - st.out) * (1.0f - std::exp (-(float) n / (sm * (float) fs)));
            lfoOut[(size_t) i].store (st.out, std::memory_order_relaxed);
            lfoPos[(size_t) i].store (xf, std::memory_order_relaxed);
            srcVal[(size_t) i] = L.bipolar ? 2.0f * st.out - 1.0f : st.out;
        }
        if (m == nullptr) return;
        for (int t = 0; t < m->numTargets; ++t)
        {
            const auto& T = m->targets[(size_t) t];
            if (T.set == nullptr || T.range == nullptr || T.n == 0) continue;
            float norm = T.base;
            for (int k = 0; k < T.n; ++k)
            {
                norm += T.depth[(size_t) k] * srcVal[(size_t) juce::jlimit (0, kSources - 1, T.lfo[(size_t) k])];
            }
            T.set (w, T.range->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm)));
        }
        sanitize (w);
    }
    void newCycle (int i)
    {
        auto& g = gens[(size_t) i];
        g.next (lfos[(size_t) i].kind, lfos[(size_t) i].grid);
        auto& sh = randShown[(size_t) i];
        for (size_t k = 0; k < sh.v.size(); ++k) sh.v[k].store (g.v[k], std::memory_order_relaxed);
        sh.steps.store (g.steps); sh.kind.store (g.kind); sh.serial.fetch_add (1);
    }

    void run (float* l, float* r, int n, int offset)
    {
        Settings w = set;
        runLfos (w, n, offset);
        const int ns = activeSlices();

        // latency and the lines that keep everything aligned
        int sliceLat[kMaxSlices] {}, maxSl = 0;
        for (int i = 0; i < ns; ++i) { sliceLat[i] = slices[(size_t) i].latencyFor (w.slice[(size_t) i].type, w.os); maxSl = std::max (maxSl, sliceLat[i]); }
        const bool linBand = w.axis == Band && w.linear;
        if (linBand != linFor) { linFor = linBand; for (auto& s : linS) s.reset(); }
        if (linBand)
        {
            double f[3]; for (int k = 0; k < 3; ++k) f[k] = juce::jlimit (20.0, 18000.0, (double) w.crossover[k]);
            if (linK.want (f)) linWant.store (true);
        }
        const int splitLat = w.axis == Texture ? texture.latency() : linBand ? linK.latency() : 0;
        const int wholeLat = wholeLatency (w);
        const int total = maxSl + splitLat + wholeLat;
        for (int c = 0; c < 2; ++c) { dryDelay[(size_t) c].setLength (total); restDelay[(size_t) c].setLength (total); }

        // the filter (on everything, or on one slice)
        double cutoff = w.cutoffHz;
        if (w.cutoffKey) cutoff = snapToKey (cutoff, w.keyTonic, w.keyMinor);
        filterHzNow = cutoff;
        filterHz.store ((float) cutoff);
        const bool filterAllOn = w.filterOn && w.filterOnSlice == 0 && w.filterMix > 0.001f;
        filterAll.set (w.filterType, cutoff, w.morph, w.spreadSt, w.res, w.filterDriveDb);
        resFilter.set (w.filterType, cutoff, w.morph, w.spreadSt, w.res, 0.0);
        for (int i = 0; i < ns; ++i) slices[(size_t) i].filter.set (w.filterType, cutoff, w.morph, w.spreadSt, w.res, w.filterDriveDb);

        // the EQ (PRE: into the distortion; POST: on the wet). Moving it from one place to the other starts it clean
        const bool eqActive = w.eqOn && (std::abs (w.eqG[0]) > 0.01f || std::abs (w.eqG[1]) > 0.01f || std::abs (w.eqG[2]) > 0.01f || std::abs (w.eqG[3]) > 0.01f);
        if (w.eqPost != eqPostFor) { eqPostFor = w.eqPost; eq.reset(); }
        if (eqActive) eq.set (fs, w.eqF, w.eqG, w.eqQ);
        const bool eqPre = eqActive && ! w.eqPost, eqPostOn = eqActive && w.eqPost;
        // the heat band
        const bool heatLoOn = w.heatLo > 20.5f, heatHiOn = w.heatHi < 19900.0f && w.heatHi < fs * 0.45;
        if (w.heatLo != heatLoFor || w.heatHi != heatHiFor)
        {
            heatLoFor = w.heatLo; heatHiFor = w.heatHi;
            for (auto& b : heatHp) b.highpass (fs, juce::jlimit (20.0, fs * 0.45, (double) w.heatLo));
            for (auto& b : heatLp) b.lowpass (fs, juce::jlimit (20.0, fs * 0.45, (double) w.heatHi));
        }
        // crossovers
        if (w.axis == Band)
            for (int k = 0; k < 3; ++k)
            {
                const double f = k < ns - 1 ? juce::jlimit (20.0, 18000.0, (double) w.crossover[k]) : fs * 0.4;
                if (std::abs (f - xoFor[k]) > 0.01)
                {
                    xoFor[k] = f;
                    for (auto& c : xo) { c.lp[(size_t) k].lowpass (fs, f); c.hp[(size_t) k].highpass (fs, f); c.dryAp[(size_t) k].set (fs, f); }
                    for (auto& c : xo) { c.ap[0].set (fs, xoFor[2]); c.ap[1].set (fs, xoFor[1]); c.ap[2].set (fs, xoFor[2]); }
                }
            }
        if (std::abs (w.tilt - tiltFor) > 1e-4f)
        {
            tiltFor = w.tilt;
            for (int c = 0; c < 2; ++c) { tiltLo[(size_t) c].shelf (false, fs, 250.0, -w.tilt * 6.0); tiltHi[(size_t) c].shelf (true, fs, 2500.0, w.tilt * 6.0); }
        }
        // resonator pitch
        double rhz = 110.0;
        if (w.pitchMode == FreeHz) rhz = 30.0 * std::pow (2000.0 / 30.0, (double) w.resPitch);
        else
        {
            const int oct = (int) std::lround (w.resPitch * 4.0) - 2;            // -2..+2 octaves around octave 2
            int note = -1;
            if (w.pitchMode == MidiNote) note = w.midiNote;
            else if (w.keyTonic >= 0) note = 36 + w.keyTonic;                   // the key's home note in octave 2
            if (note >= 0) rhz = 440.0 * std::pow (2.0, (note + 12 * oct - 69) / 12.0);
        }
        resonator.set (rhz, w.decayMs, w.resTone);
        resHz.store ((float) rhz);

        float* in[2] = { l, r != nullptr ? r : l };
        float* sl[kMaxSlices][2];
        for (int s = 0; s < kMaxSlices; ++s) for (int c = 0; c < 2; ++c) sl[s][c] = sbuf[(size_t) s].getWritePointer (c);

        // ---- in: dry kept, heat band split off, filter PRE, the split
        float band[2][kChunk];
        float colIn = 0;
        for (int i = 0; i < n; ++i)
        {
            const float mono = 0.5f * (in[0][i] + in[1][i]);
            monoIn[i] = mono;
            peakMain = std::max (peakMain, std::max (std::abs (in[0][i]), std::abs (in[1][i])));
            tracker.push (mono);
            if (side != nullptr)
            {
                const float sm = 0.5f * (side[i] + sideR[i]);
                sideMono[i] = sm; sideTracker.push (sm);
                sideEnv = std::max (std::abs (sm), sideEnv * 0.9993f);
                peakSide = std::max (peakSide, std::abs (sm));
            }
            colIn = std::max (colIn, std::abs (mono));
            // MOVE sources
            const bool hit = hits.step (std::abs (mono));
            if (hit) { hitFlag = 1; hitPending = true; }
            sinceArr[i] = hits.since;
            for (int c = 0; c < 2; ++c)
            {
                const float x = in[c][i];
                double b = x;
                if (heatLoOn) b = heatHp[(size_t) c].process (b);
                if (heatHiOn) b = heatLp[(size_t) c].process (b);
                band[c][i] = (float) b;
                restBuf[c][i] = restDelay[(size_t) c].process (x - (float) b);
                // the dry for MIX: in BAND, through the same phase turns as the bands add up to (each cut in use is
                // an all-pass on the sum), so blending dry and wet never cancels around the cuts
                double xd = x;
                if (w.axis == Band && ns > 1 && ! linBand)
                {
                    double ap = b;
                    for (int k = 0; k < ns - 1; ++k) ap = xo[(size_t) c].dryAp[(size_t) k].process (ap);
                    xd = ap + (x - b);                                    // the HEAT band's outside stays as it is
                }
                dryBuf[c][i] = dryDelay[(size_t) c].process ((float) xd);
                if (eqPre) band[c][i] = eq.process (c, band[c][i]);
                if (filterAllOn && ! w.filterPost) band[c][i] += w.filterMix * (filterAll.process (c, band[c][i]) - band[c][i]);
            }
        }
        lastPeakMain = peakMain; lastPeakSide = peakSide; peakMain = peakSide = 0;

        // ---- the MOD carrier for this chunk
        SliceProc::Carrier car;
        {
            auto mtof = [] (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); };
            double f = tracker.hz;
            const bool haveSide = side != nullptr;
            switch (w.carSource)
            {
                case CarMidi: f = w.midiNote >= 0 ? mtof (w.midiNote) : tracker.hz; break;
                case CarKey: f = w.keyTonic >= 0 ? mtof (36 + w.keyTonic) : tracker.hz; break;
                case CarFree: f = w.carHz; break;
                case CarSide: f = haveSide ? sideTracker.hz : tracker.hz; break;
                default: break;
            }
            f *= std::pow (2.0, (12.0 * std::round (w.carOct) + w.carSemi + w.carFine * 0.01) / 12.0);
            car.hz = juce::jlimit (1.0, 18000.0, f);
            car.shape = w.carShape;
            car.tracked = w.carSource == CarTrack;
            if (w.carSource == CarSide && w.carSideAudio && haveSide) { car.side = sideMono; car.sideNorm = std::max (0.05f, sideEnv); }
            carrierHz.store ((float) car.hz); trackedHz.store ((float) (w.carSource == CarSide && haveSide ? sideTracker.hz : tracker.hz));
            trackVoiced.store (w.carSource == CarSide && haveSide ? sideTracker.voiced : tracker.voiced); sideActive.store (haveSide);
        }

        // ---- MOD on the whole sound: one more MOD stage, run like a slice (oversampled, its level kept)
        SliceSettings wholeS; wholeS.type = w.wholeType; wholeS.driveDb = w.wholeDepth * 36.0f; wholeS.character = w.wholeRatio; wholeS.mix = 1.0f; wholeS.levelDb = 0.0f;
        const bool wholeOn = wholeLat >= 0 && w.wholeType >= ModFM && w.wholeType <= ModPD;
        if (wholeOn && ! w.wholePost)
        {
            float* wb[2] = { band[0], band[1] };
            whole.process (wb, n, wholeS, w.os, 0, false, false, car);
        }

        // ---- the split
        const float* bandPtr[2] = { band[0], band[1] };
        if (linBand)
        {
            // LINEAR PHASE: the slices are differences of linear-phase low-passes; they add up to the input exactly
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    float o[4] {};
                    linS[(size_t) c].tick (band[c][i], o, std::max (1, ns - 1));
                    if (ns == 1) o[0] += o[1];
                    for (int s = 0; s < kMaxSlices; ++s) sl[s][c][i] = s < ns ? o[s] : 0.0f;
                }
        }
        else if (w.axis == Band)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto& X = xo[(size_t) c];
                for (int i = 0; i < n; ++i)
                {
                    // only the cuts in use split the sound (an unused cut would still turn the phase of the top);
                    // the lower bands get all-passes for the cuts above them they did not go through, so they add up flat
                    double rest = band[c][i], sp[4] {};
                    for (int k = 0; k < ns - 1; ++k) { sp[k] = X.lp[(size_t) k].process (rest); rest = X.hp[(size_t) k].process (rest); }
                    sp[ns - 1] = rest;
                    if (ns == 4) { sp[0] = X.ap[2].process (X.ap[1].process (sp[0])); sp[1] = X.ap[0].process (sp[1]); }
                    else if (ns == 3) sp[0] = X.ap[1].process (sp[0]);
                    for (int s = 0; s < kMaxSlices; ++s) sl[s][c][i] = s < ns ? (float) sp[s] : 0.0f;
                }
            }
        }
        else if (w.axis == Texture)
        {
            float* const tl[3][2] = { { sl[0][0], sl[0][1] }, { sl[1][0], sl[1][1] }, { sl[2][0], sl[2][1] } };
            float* const* tp[3] = { tl[0], tl[1], tl[2] };
            float gate[kChunk];
            texture.process (bandPtr, tp, n, ns, gate);
            // TONE (and NOISE) are heard where the hit gate is closed, HITS where it is open: weights on the outputs
            for (int i = 0; i < n; ++i)
            {
                const float g = gate[i];
                for (int c = 0; c < 2; ++c)
                {
                    timeW[(size_t) ((0 * 2 + c) * timeWLen + timeWPos)] = 1.0f - g;
                    timeW[(size_t) ((1 * 2 + c) * timeWLen + timeWPos)] = ns == 2 ? 1.0f : 1.0f - g;
                    timeW[(size_t) ((2 * 2 + c) * timeWLen + timeWPos)] = g;
                }
                timeWPos = (timeWPos + 1) % timeWLen;
            }
            textureShares[0].store (texture.toneShare); textureShares[1].store (texture.noiseShare); textureShares[2].store (texture.hitShare);
        }
        else if (w.axis == MidSide)
        {
            // the middle (what both sides share) and the sides (what differs); the side slice runs in mono and is
            // put back as +side left, -side right
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (band[0][i] + band[1][i]), sd = 0.5f * (band[0][i] - band[1][i]);
                sl[0][0][i] = sl[0][1][i] = m;
                sl[1][0][i] = sl[1][1][i] = sd;
            }
        }
        else if (w.axis == Polarity)
        {
            for (int i = 0; i < n; ++i)
            {
                const float a = std::max (std::abs (band[0][i]), std::abs (band[1][i]));
                polEnv = a > polEnv ? a : polEnv * 0.9995f;
                const float b = w.polBias * 0.8f * polEnv;
                // both slices distort the whole sound; which one is heard follows the sign (a soft crossover a few
                // % of the level wide, so a slice whose output is not 0 at 0 never steps at the zero crossing)
                const float width = 0.10f * polEnv + 1.0e-5f;
                for (int c = 0; c < 2; ++c)
                {
                    const float x = juce::jlimit (-1.0f, 1.0f, (band[c][i] - b) / width);
                    const float wp = 0.5f + x * (0.75f - 0.25f * x * x);        // smoothstep from -1 to 1
                    timeW[(size_t) ((0 * 2 + c) * timeWLen + timeWPos)] = wp;
                    timeW[(size_t) ((1 * 2 + c) * timeWLen + timeWPos)] = 1.0f - wp;
                    sl[0][c][i] = sl[1][c][i] = band[c][i];
                }
                timeWPos = (timeWPos + 1) % timeWLen;
            }
        }
        else   // Time: every slice distorts the whole, continuous sound; their OUTPUTS are crossfaded (below)
        {
            for (int i = 0; i < n; ++i)
            {
                double ms = (double) (sinceArr[i] - (wholeOn && ! w.wholePost ? wholeLat : 0)) * 1000.0 / fs;
                if (ms < 0) ms = 1.0e9;   // the PRE stage delays the sound: the new hit has not arrived yet, this is the last one's tail
                const double c0 = w.cutMs[0], c1 = std::max (w.cutMs[0] + 4.0f, w.cutMs[1]);
                auto edge = [] (double t, double at) { const double x = juce::jlimit (0.0, 1.0, (t - (at - 1.5)) / 3.0); return 0.5 - 0.5 * std::cos (kPi * x); };
                double wh = 1.0 - edge (ms, c0), wb, wt;
                if (ns == 2) { wb = 1.0 - wh; wt = 0; }
                else { wt = edge (ms, c1); wb = std::max (0.0, 1.0 - wh - wt); }
                if (sinceArr[i] > (int) (fs * 4)) { wh = 0; wb = ns == 2 ? 1 : 0; wt = ns == 2 ? 0 : 1; }
                // a short glide (about 1 ms) so a new hit never switches slices in one step; the three still add to 1
                const float tgt[3] = { (float) wh, (float) wb, (float) wt };
                for (int k = 0; k < 3; ++k)
                {
                    timeNow[(size_t) k] += (tgt[k] - timeNow[(size_t) k]) * timeGlide;
                    for (int c = 0; c < 2; ++c) timeW[(size_t) ((k * 2 + c) * timeWLen + timeWPos)] = timeNow[(size_t) k];
                }
                timeWPos = (timeWPos + 1) % timeWLen;
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) sl[k][c][i] = band[c][i];
            }
        }
        sinceHitMs.store ((int) std::min (100000.0, hits.since * 1000.0 / fs));

        // ---- each slice
        bool anySolo = false;
        for (int i = 0; i < ns; ++i) anySolo |= w.slice[(size_t) i].solo;
        float wet[2][kChunk] {};
        float lvl[kMaxSlices] {};
        for (int s = 0; s < ns; ++s)
        {
            const bool fHere = w.filterOn && w.filterOnSlice == s + 1 && w.filterMix > 0.001f;
            slices[(size_t) s].process (sl[s], n, w.slice[(size_t) s], w.os, maxSl - sliceLat[s], fHere, w.filterPost, car, mod != nullptr ? mod->curves[(size_t) s].data() : nullptr);
            if (w.axis == Time || w.axis == Polarity || w.axis == Texture)
            {
                // the weights from maxSl samples ago: when this sound went in
                const int start = timeWPos - n - maxSl;
                for (int i = 0; i < n; ++i)
                {
                    int at = (start + i) % timeWLen; if (at < 0) at += timeWLen;
                    sl[s][0][i] *= timeW[(size_t) ((s * 2 + 0) * timeWLen + at)];
                    sl[s][1][i] *= timeW[(size_t) ((s * 2 + 1) * timeWLen + at)];
                }
            }
            const bool audible = ! w.slice[(size_t) s].mute && (! anySolo || w.slice[(size_t) s].solo);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float v = sl[s][c][i];
                    lvl[s] = std::max (lvl[s], std::abs (v));
                    if (audible) wet[c][i] += (w.axis == MidSide && s == 1 && c == 1) ? -v : v;
                }
        }
        for (int s = 0; s < kMaxSlices; ++s) sliceLevel[s].store (lvl[s]);
        if (wholeOn && w.wholePost)
        {
            float* ww[2] = { wet[0], wet[1] };
            whole.process (ww, n, wholeS, w.os, 0, false, false, car);
        }

        // ---- after: filter POST, RESONATE, TILT, DYNAMICS, LEVEL MATCH, OUTPUT, MIX, clip
        const float outG = juce::Decibels::decibelsToGain (w.outDb);
        float sumIn = 0, sumOut = 0, colMax = 0, colMin = 0;
        const float dynA = (float) std::exp (-1.0 / (0.0008 * fs)), dynS = (float) std::exp (-1.0 / (0.020 * fs)), dynR = (float) std::exp (-1.0 / (0.2 * fs));
        for (int i = 0; i < n; ++i)
        {
            const float dryL = dryBuf[0][i], dryR = dryBuf[1][i];
            // DYNAMICS: the transients of the dry sound decide a gain on the wet
            float dynG = 1.0f;
            if (std::abs (w.dynamics) > 0.001f)
            {
                const float a = std::max (std::abs (dryL), std::abs (dryR));
                dynPeak = a > dynPeak ? a : a + dynR * (dynPeak - a);
                dynFast = dynPeak > dynFast ? dynPeak + dynA * (dynFast - dynPeak) : dynPeak;
                dynSlow = dynPeak > dynSlow ? dynPeak + dynS * (dynSlow - dynPeak) : dynPeak;
                const float diffDb = 8.6858896f * std::log ((dynFast + 1e-5f) / (dynSlow + 1e-5f));
                dynG = std::exp (juce::jlimit (-18.0f, 12.0f, w.dynamics * 0.7f * std::max (0.0f, diffDb - 0.5f)) * 0.1151293f);
            }
            for (int c = 0; c < 2; ++c)
            {
                float y = wet[c][i];
                if (filterAllOn && w.filterPost) y += w.filterMix * (filterAll.process (c, y) - y);
                if (w.feedback > 0.001f)
                {
                    float ring = resonator.process (c, y, w.throughFilter ? &resFilter : nullptr, w.filterOn ? w.filterMix : 0.0f);
                    dc[(size_t) c] += 0.0005 * (ring - dc[(size_t) c]); ring -= (float) dc[(size_t) c];
                    y += w.feedback * 1.5f * ring;
                }
                if (std::abs (tiltFor) > 1e-4f) y = (float) tiltHi[(size_t) c].process (tiltLo[(size_t) c].process (y));
                if (eqPostOn) y = eq.process (c, y);
                y *= dynG;
                wet[c][i] = y;
            }
            // GLUE: one knob of bus compression on the wet, both sides together. More GLUE: lower threshold, higher
            // ratio; a soft knee; release that stretches on sustained squeeze; the average reduction is made up
            if (w.glue > 0.001f && w.glueMode == 1) ott.process (wet[0][i], wet[1][i], w.glue);
            else if (w.glue > 0.001f)
            {
                const float a = std::max (std::abs (wet[0][i]), std::abs (wet[1][i]));
                const float lvl = 20.0f * std::log10 (a + 1.0e-6f);
                glueEnv = lvl > glueEnv ? lvl + glueAtt * (glueEnv - lvl) : lvl + glueRel * (glueEnv - lvl);
                const float thr = -6.0f - 24.0f * w.glue, ratio = 1.5f + 2.5f * w.glue, knee = 6.0f;
                const float over = glueEnv - thr;
                float red = 0.0f;
                if (over > knee * 0.5f) red = over * (1.0f - 1.0f / ratio);
                else if (over > -knee * 0.5f) { const float x = over + knee * 0.5f; red = (1.0f - 1.0f / ratio) * x * x / (2.0f * knee); }
                glueAvg += glueAvgK * (red - glueAvg);
                const float gDb = -red + 0.7f * glueAvg;
                const float gg = std::exp (gDb * 0.1151293f);
                wet[0][i] *= gg; wet[1][i] *= gg;
                glueRedMax = std::max (glueRedMax, red);
            }
            sumOut += wet[0][i] * wet[0][i] + wet[1][i] * wet[1][i];
            sumIn += dryL * dryL + dryR * dryR;
        }
        if (w.glueMode == 1) { glueRedMax = std::max (glueRedMax, ott.maxDown); glueLiftMax = std::max (glueLiftMax, ott.maxUp); ott.maxDown = ott.maxUp = 0; }
        glueReduction.store (glueRedMax); glueRedMax *= 0.9f;
        glueLift.store (glueLiftMax); glueLiftMax *= 0.9f;
        if (w.glueMode != glueModeFor) { glueModeFor = w.glueMode; ott.reset(); glueEnv = -120.0f; glueAvg = 0.0f; glueRedMax = glueLiftMax = 0.0f; }
        if (w.glue <= 0.001f) { glueEnv = -120.0f; glueAvg = 0.0f; glueReduction.store (0.0f); glueLift.store (0.0f); ott.reset(); }
        // LEVEL MATCH: the wet comes out as loud as the dry went in (slow, about 0.4 s)
        {
            const float k = 1.0f - std::exp (-(float) n / (0.4f * (float) fs));
            lmIn += k * (sumIn / (float) n - lmIn); lmOut += k * (sumOut / (float) n - lmOut);
            if (w.levelMatch && lmIn > 1e-9f && lmOut > 1e-9f) lmG = juce::jlimit (0.06f, 4.0f, std::sqrt (lmIn / lmOut));
            else if (! w.levelMatch) lmG = 1.0f;
        }
        const float lmStep = (lmG - lmNow) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            lmNow += lmStep;
            for (int c = 0; c < 2; ++c)
            {
                const float dryS = dryBuf[c][i];
                const float wetS = wet[c][i] * lmNow + restBuf[c][i];
                float o = (dryS + w.mix * (wetS - dryS)) * outG;
                if (w.delta) o = (wetS - dryS) * outG;
                if (w.clip) o = softClip (o);
                if (c == 0) l[i] = o; else if (r != nullptr) r[i] = o;
            }
            const float mo = 0.5f * (l[i] + (r != nullptr ? r[i] : l[i]));
            colMax = std::max (colMax, mo); colMin = std::min (colMin, mo);
            const int p = ringPos.load (std::memory_order_relaxed);
            ringIn[(size_t) p] = monoIn[i]; ringOut[(size_t) p] = mo;
            ringPos.store ((p + 1) % kRing, std::memory_order_relaxed);
        }
        // display columns (2.5 ms each)
        colAccIn = std::max (colAccIn, colIn); colAccMax = std::max (colAccMax, colMax); colAccMin = std::min (colAccMin, colMin);
        for (int s = 0; s < 3; ++s) colAccS[s] = std::max (colAccS[s], lvl[s]);
        colCount += n;
        if (colCount >= (int) (fs * 0.0025))
        {
            const int p = cols.write.load();
            cols.inMax[(size_t) p] = colAccIn; cols.outMax[(size_t) p] = colAccMax; cols.outMin[(size_t) p] = colAccMin;
            cols.s0[(size_t) p] = colAccS[0]; cols.s1[(size_t) p] = colAccS[1]; cols.s2[(size_t) p] = colAccS[2];
            cols.hit[(size_t) p] = hitFlag; hitFlag = 0;
            cols.write.store ((p + 1) % Columns::kN);
            colCount = 0; colAccIn = colAccMax = 0; colAccMin = 0; colAccS[0] = colAccS[1] = colAccS[2] = 0;
        }
    }
    static inline float softClip (float x)
    {
        constexpr float c = 0.98855f;
        const float u = std::abs (x), wdt = 0.413f * c, lo = c - 0.5f * wdt;
        float y;
        if (u <= lo) y = u; else if (u >= c + 0.5f * wdt) y = c; else { const float d = u - lo; y = u - d * d / (2.0f * wdt); }
        return std::copysign (y, x);
    }

    double fs = 48000;
    Settings set;
    std::array<SliceProc, kMaxSlices> slices;
    SliceProc whole;       // MOD on the whole sound
    std::array<juce::AudioBuffer<float>, kMaxSlices> sbuf;
    juce::AudioBuffer<float> tbuf;
    TextureSplit texture;
    MorphFilter filterAll, resFilter;
    Resonator resonator;
    HitDetector hits;
    std::array<XO, 2> xo;
    double xoFor[3] { 0, 0, 0 };
    std::array<Biquad, 2> heatHp, heatLp, tiltLo, tiltHi;
    float heatLoFor = -1, heatHiFor = -1, tiltFor = 1e9f;
    std::array<Delay, 2> dryDelay, restDelay, splitDelay;
    lps::Kernels linK; std::array<lps::SplitN, 2> linS; std::atomic<bool> linWant { false }; bool linFor = false;   // LINEAR PHASE
    float dryBuf[2][kChunk] {}, restBuf[2][kChunk] {};
    int sinceArr[kChunk] {};
    float monoIn[kChunk] {};
    std::array<double, 2> dc {};
    float polEnv = 0;
    double filterHzNow = 800;
    struct LfoState { double ph = 0.0, lastWhole = -1.0; bool done = true; float out = 0.5f; int kind = -1, grid = -1; };
    std::array<LfoState, lfo::kLfos> lfos;
    std::array<lfo::RandomGen, lfo::kLfos> gens;
    const ModState* mod = nullptr;
    std::array<float, kSources> srcVal {};
    std::array<float, kEnvs> envState {};
    float lastPeakMain = 0, lastPeakSide = 0, peakMain = 0, peakSide = 0;
    int idleSamples = 0;
    std::vector<float> timeW; int timeWLen = 1, timeWPos = 0; float timeGlide = 0.02f;
    std::array<float, 4> timeNow { 0.0f, 1.0f, 0.0f, 0.0f };
    PitchTracker tracker, sideTracker;
    const float* side = nullptr; const float* sideR = nullptr;
    float sideMono[kChunk] {}; float sideEnv = 0.0f;
    bool hitPending = false; int lastMidiNotes = 0;
    float lmIn = 1e-6f, lmOut = 1e-6f, lmG = 1.0f, lmNow = 1.0f;
    float dynPeak = 0, dynFast = 0, dynSlow = 0;
    OttGlue ott; Eq4 eq; int glueModeFor = 0; bool eqPostFor = false;
    float glueLiftMax = 0.0f;
    float glueEnv = -120.0f, glueAvg = 0.0f, glueRedMax = 0.0f, glueAtt = 0.99f, glueRel = 0.999f, glueAvgK = 1.0e-5f;
    int lastLatency = -1, colCount = 0, hitFlag = 0;
    float colAccIn = 0, colAccMax = 0, colAccMin = 0, colAccS[3] {};
};
}
