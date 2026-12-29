// T-MINUS's engine alone: CPU for a 10 s build (THRUST 0 -> 1) with every stage on, in BUILD, FALL and EXIT; memory per engine.
// (built by hand, not by CMake): g++ -O2 -std=c++17 -I ../Source Bench.cpp
#include "TMinusDSP.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

static long rssKb() { std::ifstream f ("/proc/self/status"); std::string k; while (f >> k) { if (k == "VmRSS:") { long v; f >> v; return v; } std::string r; std::getline (f, r); } return 0; }

static double cost (double sr, int mode, bool all, int block, double* check)
{
    auto e = std::make_unique<tminus::Engine>(); e->prepare (sr, block);
    tminus::Settings s; if (all) { s.dryFade = 1; s.dim = 1; s.phaser = 1; s.flanger = 1; s.echo = 1; s.echoTime = 2; s.noisePan = 1; s.toneWave = 1; }
    e->setSettings (s);
    const int n = (int) (sr * 10); std::vector<float> L ((size_t) n), R ((size_t) n);
    uint32_t h = 1; double ph = 0;
    for (int i = 0; i < n; ++i) { h = h * 1664525u + 1013904223u; ph += 110.0 / sr; ph -= std::floor (ph); L[(size_t) i] = (float) (0.2 * (2 * ph - 1) + 0.05 * ((h >> 8) / 8388608.0 - 1)); R[(size_t) i] = L[(size_t) i] * 0.9f; }
    tminus::Transport tp; tp.has = tp.playing = true; tp.bpm = 128;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; i += block)
    {
        const int m = std::min (block, n - i); tp.ppq = i / sr * tp.bpm / 60.0;
        e->process (L.data() + i, R.data() + i, m, (double) (i + m) / n, mode, tp);
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    double sum = 0; for (int i = 0; i < n; ++i) sum += std::abs (L[(size_t) i]) + std::abs (R[(size_t) i]);
    if (check) *check = sum;
    return secs / 10.0 * 100.0;
}

int main (int argc, char** argv)
{
    if (argc > 2) { const double sr = std::atof (argv[2]); const long b = rssKb(); std::vector<std::unique_ptr<tminus::Engine>> v; for (int i = 0; i < 8; ++i) { v.push_back (std::make_unique<tminus::Engine>()); v.back()->prepare (sr, 512); }
                    std::printf ("memory at %6.0f Hz: %.2f MB per engine\n", sr, (rssKb() - b) / 8.0 / 1024); return 0; }
    if (argc > 1) { double c; std::printf ("profile %.3f %%\n", cost (48000, 0, true, 512, &c)); return 0; }
    const char* names[] = { "BUILD", "FALL", "EXIT" };
    for (double sr : { 48000.0, 96000.0 })
    {
        std::printf ("---- %.0f Hz (%% of one core, real time)\n", sr);
        for (int m = 0; m < 3; ++m) { double c; const double t = cost (sr, m, false, 512, &c); std::printf ("%-5s default stages  %6.3f %%   (sum %.6g)\n", names[m], t, c); }
        for (int m = 0; m < 3; ++m) { double c; const double t = cost (sr, m, true, 512, &c); std::printf ("%-5s every stage     %6.3f %%   (sum %.6g)\n", names[m], t, c); }
        double c; std::printf ("BUILD every stage, 32-sample blocks %6.3f %%\n", cost (sr, 0, true, 32, &c));
    }
    return 0;
}
