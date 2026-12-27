#pragma once
// ALLIGATER's curves: points to the tick on a lane of any length, the segment shapes between them, the factory shapes,
// and the hand-over of edited curves to the audio thread. JUCE-free.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace ag
{
constexpr int kLanes = 6, kBands = 4, kPatterns = 4, kMaxPoints = 4096;
constexpr int kSlots = kPatterns * kBands * kLanes;
constexpr double kTicks = 960.0;                      // ticks per beat (quarter note)
enum Lane { Gate, Duck, Filter, Time, Width, Crush };
enum Band { All, Low, Mid, High };
enum Seg { Curve, SCurve, Step, Hold, Sine, Triangle, Noise, kSegs };
inline int slotOf (int pattern, int band, int lane) { return (pattern * kBands + band) * kLanes + lane; }
inline bool laneInBand (int band, int lane) { return band == All || lane != Time; }   // TIME works on the whole sound only
// SMOOTH (0..100 %): each of its two lags' time in beats, so it rounds the same at any tempo. Squared, for fine control near 0;
// at 100 % each lag takes 1/8 beat (a square gate of a beat becomes close to a sine)
inline double smoothPoleBeats (double pct) { const double x = std::clamp (pct, 0.0, 100.0) / 100.0; return 0.125 * x * x; }
inline const char* laneName (int l) { static const char* n[] = { "GATE", "DUCK", "FILTER", "TIME", "WIDTH", "CRUSH" }; return n[std::clamp (l, 0, kLanes - 1)]; }
inline const char* segName (int s) { static const char* n[] = { "CURVE", "S-CURVE", "STEP", "HOLD", "SINE", "TRIANGLE", "NOISE" }; return n[std::clamp (s, 0, kSegs - 1)]; }

// A point: where (beats from the lane's start), how high (0..1), and the shape of the segment that starts here
// (c: -1..1, what it does depends on the segment type).
struct Point { double t = 0; float v = 0; float c = 0; int s = Curve; };

struct Shape
{
    std::vector<Point> pts { Point {} };
    double len = 8;                        // beats (2 bars of 4/4)
    std::vector<double> rises;             // where the curve goes up through the middle (for FOLLOW THE NOTES; made by tidy())
};

inline double wrap (double t, double len) { t = std::fmod (t, len); return t < 0 ? t + len : t; }
inline uint32_t hash32 (uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

// the segment from a to the next point's value vb, at u (0..1) through it
inline float segment (const Point& a, float vb, double u, uint32_t salt)
{
    const double d = (double) vb - a.v, c = std::clamp ((double) a.c, -1.0, 1.0);
    double k = u;
    switch (a.s)
    {
        case Curve:    k = std::abs (c) < 1e-6 ? u : c > 0 ? (double) std::pow ((float) u, (float) (1 + 4 * c)) : 1 - (double) std::pow ((float) (1 - u), (float) (1 - 4 * c)); break;   // (float: the curve's value is a float)
        case SCurve:   { const double st = 1 + 11 * (c + 1) * 0.5; k = 0.5 + 0.5 * std::tanh (st * (u - 0.5)) / std::tanh (st * 0.5); } break;
        case Step:     { const int n = 2 + (int) std::lround ((c + 1) * 7); k = std::min (1.0, std::floor (u * n) / (n - 1)); } break;
        case Hold:     return a.v;
        case Sine:     { const int cyc = 1 + (int) std::lround ((c + 1) * 7.5); k = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * cyc * u); } break;
        case Triangle: { const int cyc = 1 + (int) std::lround ((c + 1) * 7.5); const double f = u * cyc - std::floor (u * cyc); k = f < 0.5 ? 2 * f : 2 - 2 * f; } break;
        case Noise:    { const int n = 4 + (int) std::lround ((c + 1) * 28); const auto i = (uint32_t) std::min (n - 1, (int) (u * n)); k = (hash32 (salt * 7919u + i * 131u + 17u) & 0xffffff) / 16777215.0; } break;
        default: break;
    }
    return (float) (a.v + d * k);
}

// the value at t (0..len); hint: the segment found last time (kept by the caller, so moving along is cheap)
inline float valueAt (const Shape& s, double t, int& hint)
{
    const int n = (int) s.pts.size();
    if (n == 0) return 0;
    t = std::clamp (t, 0.0, s.len);
    auto fits = [&] (int i) { return i >= 0 && i < n && s.pts[(size_t) i].t <= t && (i + 1 == n || t < s.pts[(size_t) i + 1].t); };
    int i = hint;
    if (! fits (i))
    {
        if (fits (i + 1)) ++i;
        else { i = (int) (std::upper_bound (s.pts.begin(), s.pts.end(), t, [] (double x, const Point& p) { return x < p.t; }) - s.pts.begin()) - 1; i = std::clamp (i, 0, n - 1); }
    }
    hint = i;
    const Point& a = s.pts[(size_t) i];
    const double tb = i + 1 < n ? s.pts[(size_t) i + 1].t : s.len;
    const float vb = i + 1 < n ? s.pts[(size_t) i + 1].v : s.pts[0].v;
    const double u = tb > a.t ? (t - a.t) / (tb - a.t) : 0.0;
    return segment (a, vb, std::clamp (u, 0.0, 1.0), (uint32_t) i);
}
inline float valueAt (const Shape& s, double t) { int h = -1; return valueAt (s, t, h); }

// sorted, on the tick grid, inside the lane, the first point at 0, at most kMaxPoints; and the rising edges worked out
inline void tidy (Shape& s)
{
    s.len = std::clamp (std::round (s.len * kTicks) / kTicks, 0.25, 256.0);
    for (auto& p : s.pts) { p.t = std::round (std::clamp (p.t, 0.0, s.len) * kTicks) / kTicks; p.v = std::clamp (p.v, 0.0f, 1.0f); p.c = std::clamp (p.c, -1.0f, 1.0f); p.s = std::clamp (p.s, 0, kSegs - 1); }
    std::stable_sort (s.pts.begin(), s.pts.end(), [] (const Point& a, const Point& b) { return a.t < b.t; });
    s.pts.erase (std::remove_if (s.pts.begin(), s.pts.end(), [&] (const Point& p) { return p.t >= s.len; }), s.pts.end());
    // two points on one tick: the later one of the pair is a jump, so keep at most two per tick
    std::vector<Point> out; out.reserve (s.pts.size());
    for (auto& p : s.pts) { const size_t m = out.size(); if (m >= 2 && std::abs (out[m - 1].t - p.t) < 1e-12 && std::abs (out[m - 2].t - p.t) < 1e-12) out[m - 1] = p; else out.push_back (p); }
    s.pts.swap (out);
    if (s.pts.empty() || s.pts[0].t > 0) { Point p0; p0.t = 0; p0.v = s.pts.empty() ? 0.0f : valueAt (s, 0.0); s.pts.insert (s.pts.begin(), p0); }
    if ((int) s.pts.size() > kMaxPoints) s.pts.resize ((size_t) kMaxPoints);
    s.rises.clear();
    const int steps = 48; float prev = valueAt (s, 0.0);
    for (size_t i = 0; i < s.pts.size() && s.rises.size() < 2048; ++i)
    {
        const double a = s.pts[i].t, b = i + 1 < s.pts.size() ? s.pts[i + 1].t : s.len;
        for (int k = 1; k <= steps; ++k)
        {
            const double t = a + (b - a) * k / steps; const float v = valueAt (s, std::min (t, s.len - 1e-9));
            if (prev < 0.5f && v >= 0.5f) s.rises.push_back (a + (b - a) * (k - 1) / steps);
            prev = v;
        }
    }
}

// ---- text: "len|t,v,c,s;t,v,c,s;..." with t and len in ticks (saved with the project and in presets)
inline std::string toText (const Shape& s)
{
    std::string out; out.reserve (s.pts.size() * 20 + 16);
    char buf[64];
    std::snprintf (buf, sizeof buf, "%lld|", (long long) std::llround (s.len * kTicks)); out += buf;
    for (size_t i = 0; i < s.pts.size(); ++i)
    {
        const auto& p = s.pts[i];
        std::snprintf (buf, sizeof buf, "%s%lld,%.5g,%.4g,%d", i ? ";" : "", (long long) std::llround (p.t * kTicks), (double) p.v, (double) p.c, p.s); out += buf;
    }
    return out;
}
inline bool fromText (const std::string& text, Shape& s)
{
    const auto bar = text.find ('|'); if (bar == std::string::npos) return false;
    Shape r; r.pts.clear();
    char* end = nullptr; const double len = std::strtod (text.c_str(), &end); if (! (len > 0)) return false;
    r.len = len / kTicks;
    size_t i = bar + 1;
    while (i < text.size() && (int) r.pts.size() < kMaxPoints)
    {
        const size_t j = std::min (text.find (';', i), text.size());
        const std::string item = text.substr (i, j - i);
        double t = 0, v = 0, c = 0; int sg = 0;
        if (std::sscanf (item.c_str(), "%lf,%lf,%lf,%d", &t, &v, &c, &sg) >= 2 && std::isfinite (t) && std::isfinite (v) && std::isfinite (c))
        { Point p; p.t = t / kTicks; p.v = (float) v; p.c = (float) c; p.s = sg; r.pts.push_back (p); }
        i = j + 1;
    }
    if (r.pts.empty()) return false;
    tidy (r); s = std::move (r); return true;
}

// ---- factory shapes (presets, the SHAPES menu, and a lane's start)
inline Shape flat (float v, double len = 8) { Shape s; s.len = len; s.pts = { Point { 0, v, 0, Curve } }; tidy (s); return s; }
// a gate: one step per 'step' beats; on[i] 0 = closed, 1 = open, 2 = accent; each open step lasts 'gate' of its step and fades by 'decay' (0 = square)
inline Shape gates (const std::vector<int>& on, double step, double gate, float decay, double len)
{
    Shape s; s.len = len; s.pts.clear(); s.pts.push_back ({ 0, 0, 0, Curve });
    const int n = (int) std::lround (len / step);
    for (int i = 0; i < n; ++i)
    {
        const int o = on.empty() ? 1 : on[(size_t) i % on.size()]; if (o == 0) continue;
        const double t = i * step; const float top = o == 2 ? 1.0f : 0.78f;
        s.pts.push_back ({ t, 0, 0, Curve });
        s.pts.push_back ({ t + 1.0 / kTicks, top, decay > 0 ? -decay : 0.0f, decay > 0 ? (int) Curve : (int) Hold });
        s.pts.push_back ({ t + step * gate, decay > 0 ? top * 0.12f : top, 0, Curve });
        s.pts.push_back ({ t + step * gate + 2.0 / kTicks, 0, 0, Curve });
    }
    tidy (s); return s;
}
// a pump: down at each 'step', back up by 'back' of the step
inline Shape pump (double step, double back, float curve, double len)
{
    Shape s; s.len = len; s.pts.clear();
    for (double t = 0; t < len - 1e-9; t += step) { s.pts.push_back ({ t, 0, curve, Curve }); s.pts.push_back ({ t + step * back, 1, 0, Hold }); s.pts.push_back ({ t + step - 2.0 / kTicks, 1, 0, Curve }); }
    tidy (s); return s;
}
inline Shape wave (int kind, double period, float lo, float hi, double len)   // 0 sine, 1 triangle, 2 saw up, 3 saw down, 4 square
{
    Shape s; s.len = len; s.pts.clear();
    for (double t = 0; t < len - 1e-9; t += period)
    {
        if (kind == 0) { s.pts.push_back ({ t, lo, 0, SCurve }); s.pts.push_back ({ t + period / 2, hi, 0, SCurve }); s.pts.back().c = -0.6f; s.pts[s.pts.size() - 2].c = -0.6f; }
        else if (kind == 1) { s.pts.push_back ({ t, lo, 0, Curve }); s.pts.push_back ({ t + period / 2, hi, 0, Curve }); }
        else if (kind == 2) { s.pts.push_back ({ t, lo, 0, Curve }); s.pts.push_back ({ t + period - 1.0 / kTicks, hi, 0, Curve }); }
        else if (kind == 3) { s.pts.push_back ({ t, hi, 0, Curve }); s.pts.push_back ({ t + period - 1.0 / kTicks, lo, 0, Curve }); }
        else { s.pts.push_back ({ t, hi, 0, Hold }); s.pts.push_back ({ t + period / 2, lo, 0, Hold }); }
    }
    tidy (s); return s;
}
inline Shape randomSteps (double step, float lo, float hi, uint32_t seed, double len)
{
    Shape s; s.len = len; s.pts.clear(); int i = 0;
    for (double t = 0; t < len - 1e-9; t += step, ++i) s.pts.push_back ({ t, lo + (hi - lo) * (float) ((hash32 (seed * 977u + (uint32_t) i) & 0xffff) / 65535.0), 0, Hold });
    tidy (s); return s;
}
// what a lane holds before anything is drawn: neutral (DUCK: a pump on each beat, so turning it on does something)
inline Shape laneStart (int lane)
{
    switch (lane)
    {
        case Gate: return flat (1);
        case Duck: return pump (1, 0.55, 0.45f, 8);
        case Filter: return flat (1);
        case Time: return flat (0.5f);
        case Width: return flat (0.5f);
        default: return flat (0);
    }
}

// ---- curves edited on the message thread, read by the audio thread, without locks.
// Each slot has two copies; the window writes the one not in use and then switches. Before writing again it makes sure the
// audio thread is not still inside a block that started before the last switch.
class ShapeStore
{
public:
    ShapeStore() { for (int i = 0; i < kSlots; ++i) { const int lane = i % kLanes; buf[(size_t) i][0] = buf[(size_t) i][1] = laneStart (lane); active[(size_t) i].store (0); } }
    // message thread
    void publish (int slot, const Shape& s)
    {
        if (slot < 0 || slot >= kSlots) return;
        const auto t0 = std::chrono::steady_clock::now();
        while (reading.load() && serial.load() == flipSerial[(size_t) slot])
        {
            if (std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds (250)) break;
            std::this_thread::yield();
        }
        const int w = 1 - active[(size_t) slot].load();
        buf[(size_t) slot][(size_t) w] = s;
        active[(size_t) slot].store (w);
        flipSerial[(size_t) slot] = serial.load();
    }
    const Shape& peek (int slot) const { return buf[(size_t) slot][(size_t) active[(size_t) slot].load()]; }     // (message thread: the current copy)
    // audio thread: around each block
    void begin (const Shape** out)
    {
        serial.fetch_add (1); reading.store (true);
        for (int i = 0; i < kSlots; ++i) out[i] = &buf[(size_t) i][(size_t) active[(size_t) i].load()];
    }
    void end() { reading.store (false); }
private:
    std::array<std::array<Shape, 2>, kSlots> buf;
    std::array<std::atomic<int>, kSlots> active;
    std::array<uint64_t, kSlots> flipSerial {};
    std::atomic<uint64_t> serial { 0 };
    std::atomic<bool> reading { false };
};
} // namespace ag
