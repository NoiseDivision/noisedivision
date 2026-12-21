// EngineFuzz: the engine alone under random settings, with INSPECT, ECO, auditions and time jumps thrown in.
// Build with the memory and undefined-behaviour checkers:  g++ -O1 -g -std=c++17 -fsanitize=address,undefined tests/EngineFuzz.cpp
#include "../Source/RecallDSP.h"
#include <cstdio>
#include <vector>
using namespace recall;
int main()
{
    Rng g; g.s = 12345; auto u = [&] { return 0.5 * (g.next() + 1.0); }; int bad = 0; double worst = 0; long blocks = 0;
    for (double sr : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Engine e; e.prepare (sr); Params p;
        for (int round = 0; round < 140; ++round)
        {
            const int kind = round % 7;                                  // all lowest, all highest, then random
            auto v = [&] (double lo, double hi) { return kind == 0 ? lo : (kind == 1 ? hi : lo + (hi - lo) * u()); };
            p.style = (int) (u() * kStyles) % kStyles; p.timeSec = v (0.005, 2.0); p.feedback = v (0.0, 1.05); p.swing = v (-0.5, 0.5); p.feel = v (-0.1, 0.1); p.accent = v (-1, 1);
            p.pingPong = u() > 0.6; p.width = v (0, 2); p.lowCut = v (20, 1000); p.highCut = v (1000, 20000); p.dry = v (0, 1); p.wet = v (0, 1); p.rightRatio = v (0.5, 2.0); p.age = v (0, 2);
            p.reverse = u() > 0.7; p.beatPhase = u() > 0.5 ? u() : -1.0; p.mod = v (0, 1); p.listen = u() > 0.8; p.clear = v (0, 1); p.throwMode = (int) (u() * 3) % 3; p.throwHold = u() > 0.5;
            p.throwGap = v (0.04, 0.3); p.throwUnder = v (0, 1); p.throwRing = v (0, 1); p.freeze = u() > 0.85; p.eco = u() > 0.6; p.inspect = u() > 0.7; p.drive = v (0, 18);
            for (int k = 0; k < 6; ++k) { p.repGain[k] = v (0.063, 4.0); p.repPan[k] = v (-1, 1); p.repMute[k] = u() > 0.8; }
            const int block = 1 + (int) (u() * 2000); std::vector<float> L ((size_t) block), R ((size_t) block), K ((size_t) block);
            for (int b = 0; b < 12; ++b)
            {
                if (u() > 0.5) { p.timeSec = v (0.005, 2.0); }           // the time jumps while it plays
                if (u() > 0.6) e.audition ((int) (u() * 8) - 1); e.audHold.store (u() > 0.5);
                if (b == 6 && u() > 0.5) p.inspect = ! p.inspect;
                e.setParams (p);
                for (int i = 0; i < block; ++i) { const double x = (u() > 0.3 ? 0.8 * g.next() : 0.0) * (b % 3 == 2 ? 0.0 : 1.0); L[(size_t) i] = (float) x; R[(size_t) i] = (float) (u() > 0.5 ? x : -x); K[(size_t) i] = (float) g.next(); }
                if (u() > 0.5) e.process (L.data(), R.data(), block, K.data(), K.data()); else e.process (L.data(), R.data(), block);
                for (int i = 0; i < block; ++i) { const double a = std::abs ((double) L[(size_t) i]), c = std::abs ((double) R[(size_t) i]); if (! std::isfinite (a) || ! std::isfinite (c)) ++bad; else worst = std::max (worst, std::max (a, c)); }
                ++blocks;
            }
        }
    }
    std::printf ("%ld blocks at six sample rates: %d samples not finite, loudest sample %.1f dBFS\n", blocks, bad, 20 * std::log10 (worst + 1e-12));
    std::printf (bad == 0 && worst < 4.0 ? "ALL OK\n" : "FAILED\n"); return bad == 0 && worst < 4.0 ? 0 : 1;
}
