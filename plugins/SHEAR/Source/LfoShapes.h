#pragma once
// SHEAR's LFO shapes: drawn shapes (points joined by bendable segments) and random shapes that make a new
// cycle every time round. Shared by the engine (audio) and the editor (drawing, presets).
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lfo
{
constexpr int kLfos = 4;
constexpr int kMaxPts = 64;
constexpr int kMaxSteps = 32;

struct Pt { float x = 0, y = 0, c = 0; };   // c bends the segment that starts here: < 0 fast start, > 0 slow start

enum Random { RNone = 0, RSmooth, RSteps, RDrift, RJitter, RGates, RSparks, RChaos, RRamps, RFlutter, RDice, RShark, kRandoms };
inline const char* randomName (int r)
{
    static const char* n[kRandoms] = { "", "SMOOTH RANDOM", "RANDOM STEPS", "DRIFT", "JITTER SINE", "RANDOM GATES", "SPARKS",
                                       "CHAOS", "RANDOM RAMPS", "FLUTTER", "DICE", "RANDOM SHARK" };
    return n[juce::jlimit (0, kRandoms - 1, r)];
}

// the grid: steps across one cycle (0 = off). For random shapes it is the number of random steps.
inline const std::array<int, 9>& gridSizes() { static const std::array<int, 9> g { 0, 2, 3, 4, 6, 8, 12, 16, 32 }; return g; }

struct Shape
{
    int n = 2;
    std::array<Pt, kMaxPts> p {};
    int random = RNone;
    int grid = 8;
    juce::String name;          // not used by the engine

    Shape() { p[0] = { 0, 0, 0 }; p[1] = { 1, 1, 0 }; }
};

inline float bend (float t, float c)
{
    if (std::abs (c) < 1.0e-3f) return t;
    const float k = c * 8.0f;
    return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
}

// a drawn shape at x (0..1)
inline float evalDrawn (const Shape& s, float x)
{
    if (s.n <= 0) return 0.0f;
    if (x <= s.p[0].x) return s.p[0].y;
    for (int i = 0; i < s.n - 1; ++i)
    {
        const Pt& a = s.p[(size_t) i]; const Pt& b = s.p[(size_t) i + 1];
        if (x <= b.x)
        {
            if (b.x - a.x <= 1.0e-6f) continue;           // a vertical step: the next segment takes over
            return a.y + (b.y - a.y) * bend ((x - a.x) / (b.x - a.x), a.c);
        }
    }
    return s.p[(size_t) s.n - 1].y;
}

inline juce::String toString (const Shape& s)
{
    juce::String out;
    for (int i = 0; i < s.n; ++i) out << juce::String (s.p[(size_t) i].x, 4) << "," << juce::String (s.p[(size_t) i].y, 4) << "," << juce::String (s.p[(size_t) i].c, 3) << (i < s.n - 1 ? ";" : "");
    return out;
}
inline void fromString (Shape& s, const juce::String& str)
{
    auto parts = juce::StringArray::fromTokens (str, ";", "");
    s.n = 0;
    for (auto& p : parts)
    {
        auto v = juce::StringArray::fromTokens (p, ",", "");
        if (v.size() < 2 || s.n >= kMaxPts) continue;
        s.p[(size_t) s.n++] = { juce::jlimit (0.0f, 1.0f, v[0].getFloatValue()), juce::jlimit (0.0f, 1.0f, v[1].getFloatValue()), v.size() > 2 ? juce::jlimit (-1.0f, 1.0f, v[2].getFloatValue()) : 0.0f };
    }
    if (s.n < 2) { s.n = 2; s.p[0] = { 0, 0, 0 }; s.p[1] = { 1, 1, 0 }; }
    s.p[0].x = 0.0f; s.p[(size_t) s.n - 1].x = 1.0f;
}

// ---------------------------------------------------------------- random shapes: a fresh cycle every time round
struct RandomGen
{
    int kind = RSmooth, steps = 8;
    std::array<float, kMaxSteps * 2 + 2> v {};
    RandomGen() { v.fill (0.5f); }        // the first cycle starts from the middle (not the bottom), then wanders
    uint32_t rng = 0x2545F491u;
    float chaosX = 0.37f;

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng >> 8) * (1.0f / 16777216.0f); }

    // a new cycle; the first value carries on from where the last cycle ended, so smooth shapes never jump
    void next (int k, int gridSteps)
    {
        kind = k;
        steps = juce::jlimit (2, kMaxSteps, gridSteps > 0 ? gridSteps : 8);
        const float carry = v[(size_t) steps];
        v[0] = carry;
        for (int i = 1; i <= steps * 2; ++i)
        {
            float r = rnd();
            switch (kind)
            {
                case RDrift: r = juce::jlimit (0.0f, 1.0f, v[(size_t) i - 1] + (r - 0.5f) * 0.3f); break;
                case RChaos: chaosX = 3.93f * chaosX * (1.0f - chaosX); if (chaosX < 0.001f || chaosX > 0.999f) chaosX = 0.2f + 0.6f * rnd(); r = chaosX; break;
                case RDice: r = std::round (r * 4.0f) / 4.0f; break;
                default: break;
            }
            v[(size_t) i] = r;
        }
    }

    float eval (float x) const
    {
        const float pos = juce::jlimit (0.0f, 0.99999f, x) * (float) steps;
        const int i = (int) pos; const float f = pos - (float) i;
        const float a = v[(size_t) i], b = v[(size_t) i + 1];
        auto cosi = [] (float p, float q, float t) { const float w = 0.5f - 0.5f * std::cos (3.14159265f * t); return p + (q - p) * w; };
        switch (kind)
        {
            case RSmooth: case RDrift: case RChaos: return cosi (a, b, f);
            case RSteps: case RDice: return b;
            case RJitter:
            {
                const float amp = 0.55f + 0.45f * cosi (a, b, f);
                return juce::jlimit (0.0f, 1.0f, 0.5f + 0.48f * amp * std::sin (6.2831853f * x) + 0.12f * (cosi (a, b, f) - 0.5f));
            }
            case RGates:
            {
                const float g = b > 0.42f ? 1.0f : 0.0f, gp = a > 0.42f ? 1.0f : 0.0f;
                if (f < 0.06f) return gp + (g - gp) * (f / 0.06f);
                if (f > 0.85f && g > 0.5f) return 1.0f - (f - 0.85f) / 0.15f;   // a short gap at the end of an open step
                return g;
            }
            case RSparks: return b > 0.55f ? ((b - 0.55f) / 0.45f) * std::exp (-f * 7.0f) * std::min (1.0f, f * 40.0f) : 0.0f;
            case RRamps: { const float p = v[(size_t) (2 * i + 1)], q = v[(size_t) (2 * i + 2)]; return p + (q - p) * f; }
            case RFlutter: return 0.5f + 0.32f * (cosi (a, b, f) - 0.5f) + 0.12f * (v[(size_t) (i + steps) % (v.size() - 1)] - 0.5f) * std::sin (6.2831853f * f * 3.0f);
            case RShark:
            {
                const float h = 0.3f + 0.7f * b;
                return f < 0.5f ? h * bend (f * 2.0f, -0.6f) : h * (1.0f - bend ((f - 0.5f) * 2.0f, -0.6f));
            }
            default: return 0.5f;
        }
    }
};

// ---------------------------------------------------------------- rates
struct Division { const char* name; double beats; };
inline const std::vector<Division>& divisions()
{
    static const std::vector<Division> d {
        { "8 BARS", 32 }, { "4 BARS", 16 }, { "2 BARS", 8 }, { "1 BAR", 4 }, { "1/2D", 3 }, { "1/2", 2 }, { "1/2T", 4.0 / 3 },
        { "1/4D", 1.5 }, { "1/4", 1 }, { "1/4T", 2.0 / 3 }, { "1/8D", 0.75 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3 },
        { "1/16D", 0.375 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6 }, { "1/32", 0.125 }, { "1/32T", 1.0 / 12 }, { "1/64", 0.0625 } };
    return d;
}
inline int defaultDivision() { return 8; }   // 1/4

enum Trigger { TrFree = 0, TrSync, TrRetrig, TrOneShot };

// ---------------------------------------------------------------- the preset shapes
struct Factory { const char* group; const char* name; Shape shape; };

inline Shape make (std::initializer_list<Pt> pts, int grid = 8)
{
    Shape s; s.n = 0;
    for (auto& p : pts) if (s.n < kMaxPts) s.p[(size_t) s.n++] = p;
    s.grid = grid;
    return s;
}
inline Shape makeRandom (int kind, int grid) { Shape s; s.random = kind; s.grid = grid; s.n = 2; s.p[0] = { 0, 0.5f, 0 }; s.p[1] = { 1, 0.5f, 0 }; return s; }
// on / off steps with a short ramp at each edge
inline Shape gates (std::initializer_list<int> pattern, int grid)
{
    Shape s; s.n = 0; s.grid = grid;
    const int N = (int) pattern.size(); int i = 0;
    for (int on : pattern)
    {
        const float x0 = (float) i / N, x1 = (float) (i + 1) / N, w = (x1 - x0);
        const float y = on ? 1.0f : 0.0f;
        if (s.n + 4 > kMaxPts) break;
        s.p[(size_t) s.n++] = { x0, 0.0f, 0 };
        if (on) { s.p[(size_t) s.n++] = { x0 + w * 0.04f, y, 0 }; s.p[(size_t) s.n++] = { x1 - w * 0.18f, y, 0.3f }; }
        ++i;
    }
    s.p[(size_t) s.n++] = { 1.0f, 0.0f, 0 };
    return s;
}
inline Shape steps (std::initializer_list<float> vals, int grid)
{
    Shape s; s.n = 0; s.grid = grid;
    const int N = (int) vals.size(); int i = 0;
    for (float v : vals)
    {
        if (s.n + 2 > kMaxPts) break;
        s.p[(size_t) s.n++] = { (float) i / N, v, 0 };
        s.p[(size_t) s.n++] = { (float) (i + 1) / N, v, 0 };
        ++i;
    }
    return s;
}

inline const std::vector<Factory>& factory()
{
    static const std::vector<Factory> f = []
    {
        const float sb = 0.275f;     // the bend that makes four segments a sine
        std::vector<Factory> v {
            // BASIC
            { "BASIC", "SINE", make ({ { 0, 0.5f, -sb }, { 0.25f, 1, sb }, { 0.5f, 0.5f, -sb }, { 0.75f, 0, sb }, { 1, 0.5f, 0 } }, 4) },
            { "BASIC", "TRIANGLE", make ({ { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } }, 4) },
            { "BASIC", "SAW UP", make ({ { 0, 0, 0 }, { 1, 1, 0 } }, 4) },
            { "BASIC", "SAW DOWN", make ({ { 0, 1, 0 }, { 1, 0, 0 } }, 4) },
            { "BASIC", "SQUARE", make ({ { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } }, 2) },
            { "BASIC", "PULSE", make ({ { 0, 1, 0 }, { 0.25f, 1, 0 }, { 0.25f, 0, 0 }, { 1, 0, 0 } }, 4) },
            { "BASIC", "HALF SINE", make ({ { 0, 0, -0.35f }, { 0.5f, 1, 0.35f }, { 1, 0, 0 } }, 4) },
            // RHYTHMIC
            { "RHYTHMIC", "TRANCE GATE", gates ({ 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0 }, 16) },
            { "RHYTHMIC", "DOTTED GATE", gates ({ 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0 }, 16) },
            { "RHYTHMIC", "TRIPLET GATE", gates ({ 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0 }, 12) },
            { "RHYTHMIC", "CHOP", gates ({ 1, 0, 1, 0, 1, 0, 1, 0 }, 8) },
            { "RHYTHMIC", "SIDECHAIN", make ({ { 0, 0, -0.55f }, { 0.6f, 1, 0 }, { 1, 1, 0 } }, 4) },
            { "RHYTHMIC", "SIDECHAIN 1/8", make ({ { 0, 0, -0.55f }, { 0.32f, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, -0.55f }, { 0.82f, 1, 0 }, { 1, 1, 0 } }, 8) },
            { "RHYTHMIC", "DOUBLE HUMP", make ({ { 0, 0, -0.35f }, { 0.25f, 1, 0.35f }, { 0.5f, 0, -0.35f }, { 0.75f, 1, 0.35f }, { 1, 0, 0 } }, 4) },
            { "RHYTHMIC", "BOUNCE", make ({ { 0, 0, -0.4f }, { 0.2f, 1, 0.4f }, { 0.4f, 0, -0.4f }, { 0.55f, 0.6f, 0.4f }, { 0.7f, 0, -0.4f }, { 0.8f, 0.35f, 0.4f },
                                            { 0.9f, 0, -0.4f }, { 0.95f, 0.18f, 0.4f }, { 1, 0, 0 } }, 8) },
            { "RHYTHMIC", "STAIRS", steps ({ 0.0f, 0.333f, 0.667f, 1.0f }, 4) },
            // STEPS & RAMPS
            { "STEPS & RAMPS", "4 STEPS", steps ({ 0.2f, 0.8f, 0.5f, 1.0f }, 4) },
            { "STEPS & RAMPS", "8 STEPS", steps ({ 0.0f, 0.6f, 0.3f, 0.9f, 0.15f, 0.75f, 0.45f, 1.0f }, 8) },
            { "STEPS & RAMPS", "16 STEPS", steps ({ 0.9f, 0.1f, 0.6f, 0.3f, 1.0f, 0.2f, 0.7f, 0.4f, 0.85f, 0.05f, 0.55f, 0.35f, 0.95f, 0.25f, 0.65f, 0.45f }, 16) },
            { "STEPS & RAMPS", "EXP RISE", make ({ { 0, 0, 0.6f }, { 1, 1, 0 } }, 4) },
            { "STEPS & RAMPS", "EXP FALL", make ({ { 0, 1, -0.6f }, { 1, 0, 0 } }, 4) },
            { "STEPS & RAMPS", "RISER", make ({ { 0, 0, 0.5f }, { 0.9f, 1, 0 }, { 1, 0, 0 } }, 8) },
            // SHARK FIN
            { "SHARK FIN", "SHARK FIN", make ({ { 0, 0, -0.6f }, { 0.5f, 1, -0.6f }, { 1, 0, 0 } }, 4) },
            { "SHARK FIN", "SHARK FIN x2", make ({ { 0, 0, -0.6f }, { 0.25f, 1, -0.6f }, { 0.5f, 0, -0.6f }, { 0.75f, 1, -0.6f }, { 1, 0, 0 } }, 4) },
            { "SHARK FIN", "SHARK FIN x4", make ({ { 0, 0, -0.6f }, { 0.125f, 1, -0.6f }, { 0.25f, 0, -0.6f }, { 0.375f, 1, -0.6f }, { 0.5f, 0, -0.6f },
                                                   { 0.625f, 1, -0.6f }, { 0.75f, 0, -0.6f }, { 0.875f, 1, -0.6f }, { 1, 0, 0 } }, 8) },
            { "SHARK FIN", "REVERSE SHARK", make ({ { 0, 0, 0.6f }, { 0.5f, 1, 0.6f }, { 1, 0, 0 } }, 4) },
            { "SHARK FIN", "SHARK FALL", make ({ { 0, 1, -0.6f }, { 1, 0, 0 } }, 4) },
            { "SHARK FIN", "SOFT SHARK", make ({ { 0, 0, -0.3f }, { 0.6f, 1, -0.3f }, { 1, 0, 0 } }, 4) },
            // SOUND DESIGN
            { "SOUND DESIGN", "WOBBLE", make ({ { 0, 1, -0.3f }, { 0.35f, 0, 0.2f }, { 1, 1, 0 } }, 4) },
            { "SOUND DESIGN", "WUB", make ({ { 0, 1, -0.4f }, { 0.12f, 0.1f, 0.3f }, { 0.5f, 1, -0.4f }, { 0.62f, 0.1f, 0.3f }, { 1, 1, 0 } }, 8) },
            { "SOUND DESIGN", "YOI", make ({ { 0, 0.2f, 0.35f }, { 0.45f, 1, -0.35f }, { 0.55f, 0.35f, 0.2f }, { 1, 0.2f, 0 } }, 8) },
            { "SOUND DESIGN", "SPIKES", make ({ { 0, 0, -0.5f }, { 0.04f, 1, -0.5f }, { 0.25f, 0, -0.5f }, { 0.29f, 1, -0.5f }, { 0.5f, 0, -0.5f }, { 0.54f, 1, -0.5f },
                                                { 0.75f, 0, -0.5f }, { 0.79f, 1, -0.5f }, { 1, 0, 0 } }, 4) },
            { "SOUND DESIGN", "ZIGZAG", make ({ { 0, 0, 0 }, { 0.25f, 1, 0 }, { 0.5f, 0.2f, 0 }, { 0.75f, 0.8f, 0 }, { 1, 0, 0 } }, 4) },
            { "SOUND DESIGN", "STUTTER", gates ({ 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 }, 32) },
            { "SOUND DESIGN", "ACCELERATE", make ({ { 0, 0, 0 }, { 0.25f, 1, 0 }, { 0.42f, 0, 0 }, { 0.56f, 1, 0 }, { 0.67f, 0, 0 }, { 0.76f, 1, 0 }, { 0.83f, 0, 0 },
                                                    { 0.88f, 1, 0 }, { 0.92f, 0, 0 }, { 0.95f, 1, 0 }, { 0.975f, 0, 0 }, { 1, 1, 0 } }, 8) },
            // RANDOM (a new cycle every time round)
            { "RANDOM", "SMOOTH RANDOM", makeRandom (RSmooth, 8) },
            { "RANDOM", "RANDOM STEPS", makeRandom (RSteps, 8) },
            { "RANDOM", "DRIFT", makeRandom (RDrift, 4) },
            { "RANDOM", "JITTER SINE", makeRandom (RJitter, 4) },
            { "RANDOM", "RANDOM GATES", makeRandom (RGates, 16) },
            { "RANDOM", "SPARKS", makeRandom (RSparks, 16) },
            { "RANDOM", "CHAOS", makeRandom (RChaos, 8) },
            { "RANDOM", "RANDOM RAMPS", makeRandom (RRamps, 4) },
            { "RANDOM", "FLUTTER", makeRandom (RFlutter, 16) },
            { "RANDOM", "DICE", makeRandom (RDice, 8) },
            { "RANDOM", "RANDOM SHARK", makeRandom (RShark, 4) },
        };
        for (auto& e : v) e.shape.name = e.name;
        return v;
    }();
    return f;
}
inline Shape factoryShape (const juce::String& name)
{
    for (auto& f : factory()) if (name == f.name) return f.shape;
    return factory()[0].shape;
}

// ---------------------------------------------------------------- DRAW: transfer curves (input -1..1 across, output -1..1 up)
inline const std::vector<Factory>& curveFactory()
{
    static const std::vector<Factory> f = []
    {
        std::vector<Factory> v {
            { "SMOOTH", "SOFT S", make ({ { 0, 0, 0.5f }, { 0.5f, 0.5f, -0.5f }, { 1, 1, 0 } }, 8) },
            { "SMOOTH", "HARD S", make ({ { 0, 0, 0.85f }, { 0.5f, 0.5f, -0.85f }, { 1, 1, 0 } }, 8) },
            { "SMOOTH", "LINEAR", make ({ { 0, 0, 0 }, { 1, 1, 0 } }, 8) },
            { "SMOOTH", "WARM ASYM", make ({ { 0, 0.15f, 0.6f }, { 0.5f, 0.5f, -0.35f }, { 1, 1, 0 } }, 8) },
            { "CLIP", "CLIP", make ({ { 0, 0.1f, 0 }, { 0.3f, 0.1f, 0 }, { 0.7f, 0.9f, 0 }, { 1, 0.9f, 0 } }, 8) },
            { "CLIP", "DEAD ZONE", make ({ { 0, 0, 0 }, { 0.42f, 0.5f, 0 }, { 0.58f, 0.5f, 0 }, { 1, 1, 0 } }, 8) },
            { "CLIP", "RECTIFY", make ({ { 0, 1, 0 }, { 0.5f, 0.5f, 0 }, { 1, 1, 0 } }, 8) },
            { "FOLD", "FOLD", make ({ { 0, 0.5f, 0 }, { 0.2f, 0, 0 }, { 0.5f, 0.5f, 0 }, { 0.8f, 1, 0 }, { 1, 0.5f, 0 } }, 8) },
            { "FOLD", "DOUBLE FOLD", make ({ { 0, 0.5f, 0 }, { 0.12f, 1, 0 }, { 0.3f, 0, 0 }, { 0.5f, 0.5f, 0 }, { 0.7f, 1, 0 }, { 0.88f, 0, 0 }, { 1, 0.5f, 0 } }, 8) },
            { "FOLD", "SINE FOLD", make ({ { 0, 0.5f, 0.35f }, { 0.15f, 0, -0.35f }, { 0.325f, 0.5f, 0.35f }, { 0.5f, 0.5f, 0 }, { 0.675f, 0.5f, 0.35f }, { 0.85f, 1, -0.35f }, { 1, 0.5f, 0 } }, 8) },
            { "STEPS", "STEPS 4", steps ({ 0.0f, 0.333f, 0.667f, 1.0f }, 4) },
            { "STEPS", "STEPS 8", steps ({ 0.0f, 0.14f, 0.29f, 0.43f, 0.57f, 0.71f, 0.86f, 1.0f }, 8) },
            { "STEPS", "SPIKE", make ({ { 0, 0.5f, 0 }, { 0.45f, 0.5f, 0 }, { 0.5f, 1, 0 }, { 0.55f, 0.5f, 0 }, { 1, 0.5f, 0 } }, 8) },
        };
        for (auto& e : v) e.shape.name = e.name;
        return v;
    }();
    return f;
}
inline Shape curveShape (const juce::String& name)
{
    for (auto& f : curveFactory()) if (name == f.name) return f.shape;
    return curveFactory()[0].shape;
}
}
