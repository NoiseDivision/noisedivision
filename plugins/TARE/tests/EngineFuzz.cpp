// Random settings, changed every block, at six sample rates, with silence, noise, full-scale clicks and DC coming in.
// The output must stay finite and inside a sensible range. Build with -fsanitize=address,undefined to catch memory mistakes.
//   g++ -O1 -g -std=c++17 -fsanitize=address,undefined tests/EngineFuzz.cpp -o EngineFuzz && ./EngineFuzz
#include "../Source/TareDSP.h"
#include <chrono>
#include <cstdio>
#include <random>
using namespace tare;
int main()
{
    std::mt19937 g (2026); auto u = [&] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (g); }; auto coin = [&] { return (g() & 1u) != 0; };
    long blocks = 0, bad = 0; double loudest = 0;
    for (double sr : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Engine e; e.prepare (sr, 4096); std::vector<float> L (4096), R (4096);
        for (int round = 0; round < 1500; ++round, ++blocks)
        {
            auto& p = e.p; const int kind = (int) (g() % 6);
            if (round % 3 == 0)
            {
                p.trimDb = u (-24, 24); p.gainDb = u (-24, 12); p.matchDb = coin() ? 0 : u (-24, 24); p.polL = coin(); p.polR = coin(); p.swap = coin(); p.mono = coin(); p.mute = (g() % 8) == 0; p.dc = coin(); p.muteNow = (g() % 8) == 0;
                p.panMode = (int) (g() % 2); p.pan = coin() ? u (-1, 1) : (coin() ? 1 : -1); p.width = coin() ? u (0, 2) : (coin() ? 0 : 2); p.bassOn = coin(); p.bassHz = u (40, 400); p.bassMode = (int) (g() % 4); p.hearLows = (g() % 5) == 0;
                p.lowCutHz = coin() ? 0 : u (20, 500); p.highCutHz = coin() ? 0 : u (1000, 20000); p.delaySamples = coin() ? 0 : (int) u (0, 0.02 * sr); p.monitor = (int) (g() % 5); p.dim = coin();
                if (round % 30 == 0) e.learner.start(); if (round % 30 == 20) { e.learner.on = false; (void) e.learner.result ((int) (g() % 3)); }
            }
            const int n = 1 + (int) (g() % 4096);
            for (int i = 0; i < n; ++i)
            {
                float a = 0, b = 0;
                switch (kind) { case 0: break; case 1: a = (float) u (-1, 1); b = (float) u (-1, 1); break; case 2: a = b = (i % 97 == 0) ? 1.0f : 0.0f; break; case 3: a = 0.8f; b = -0.8f; break;
                                case 4: a = (float) std::sin (i * 0.01); b = -a; break; default: a = (float) u (-1e-6, 1e-6); b = a; }
                L[(size_t) i] = a; R[(size_t) i] = b;
            }
            e.process (L.data(), R.data(), n);
            for (int i = 0; i < n; ++i) { if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) ++bad; loudest = std::max (loudest, (double) std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i]))); }
            for (auto* m : { &e.meters.weighLufs, &e.meters.weighVuDb, &e.meters.corr, &e.meters.outL, &e.meters.inLufs, &e.meters.outLufs }) if (! std::isfinite (m->load())) ++bad;
        }
    }
    // the most the settings can add: TRIM 24 + MATCH 24 + GAIN 12 dB, width 200 % on opposed sides (x2), a filter's overshoot
    std::printf ("%ld blocks at six sample rates: %ld values not finite, loudest sample %.1f dBFS (the settings allow up to about +72)\n", blocks, bad, lin2db (loudest));
    // how much processor time: everything on, 48 kHz
    Engine e; e.prepare (48000, 512); auto& p = e.p; p.trimDb = 3; p.gainDb = -2; p.dc = true; p.width = 1.3; p.pan = 0.2; p.panMode = 1; p.bassOn = true; p.bassMode = 3; p.lowCutHz = 40; p.highCutHz = 15000; p.delaySamples = 100; p.monitor = 3;
    std::vector<float> L (512), R (512); for (int i = 0; i < 512; ++i) { L[(size_t) i] = (float) std::sin (i * 0.05); R[(size_t) i] = (float) std::cos (i * 0.031); }
    const auto t0 = std::chrono::steady_clock::now(); const int reps = 20000; for (int k = 0; k < reps; ++k) e.process (L.data(), R.data(), 512);
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    Engine d; d.prepare (48000, 512); const auto t1 = std::chrono::steady_clock::now(); for (int k = 0; k < reps; ++k) d.process (L.data(), R.data(), 512);
    const double ms2 = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t1).count();
    std::printf ("processor time at 48 kHz: %.2f %% of one core with everything on, %.2f %% with nothing on (the meters)\n", 100.0 * ms / (reps * 512 / 48.0), 100.0 * ms2 / (reps * 512 / 48.0));
    std::printf (bad == 0 && loudest < 5000.0 ? "ALL OK\n" : "FAILED\n"); return bad == 0 ? 0 : 1;
}
