// Render outDir : each style on the same synthetic phrase (plucked notes, then a snare-like hit), as raw 32-bit float stereo at 48 kHz
#include "../Source/RecallDSP.h"
#include <cstdio>
#include <string>
#include <vector>
using namespace recall;
int main (int argc, char** argv)
{
    if (argc < 2) return 1; const double SR = 48000; const int N = (int) (7.0 * SR);
    std::vector<float> src ((size_t) N, 0.0f); Rng g;
    const double notes[][2] = { { 0.0, 220.0 }, { 0.25, 277.2 }, { 0.5, 329.6 }, { 0.875, 440.0 }, { 3.0, 0 }, { 3.5, 329.6 }, { 3.75, 277.2 }, { 4.0, 220.0 } };
    for (auto& nt : notes)
    {
        const int a = (int) (nt[0] * SR); double lp = 0;
        for (int i = 0; i < (int) (0.5 * SR) && a + i < N; ++i)
        {
            const double t = i / SR; double x;
            if (nt[1] > 0) { const double ph = std::fmod (nt[1] * t, 1.0); const double saw = 2 * ph - 1; const double cut = 0.04 + 0.5 * std::exp (-t / 0.06); lp += cut * (saw - lp); x = 0.45 * lp * std::exp (-t / 0.18); }
            else x = 0.5 * g.next() * std::exp (-t / 0.07) + 0.3 * std::sin (2 * kPi * 190 * t) * std::exp (-t / 0.05);
            src[(size_t) (a + i)] += (float) x;
        }
    }
    for (int s = -1; s < kStyles; ++s)
    {
        std::vector<float> L (src), R (src);
        if (s >= 0) { Engine e; Params p; p.style = s; p.timeSec = 0.3125; p.feedback = 0.55; p.dry = 1.0; p.wet = 0.84; e.p = p; e.prepare (SR); for (int i = 0; i < N; i += 256) e.process (L.data() + i, R.data() + i, std::min (256, N - i)); }
        const std::string name = std::string (argv[1]) + "/" + (s < 0 ? "0-dry" : std::to_string (s + 1) + "-" + kStyleNames[s]) + ".raw";
        FILE* f = std::fopen (name.c_str(), "wb"); for (int i = 0; i < N; ++i) { std::fwrite (&L[(size_t) i], 4, 1, f); std::fwrite (&R[(size_t) i], 4, 1, f); } std::fclose (f);
    }
    return 0;
}
