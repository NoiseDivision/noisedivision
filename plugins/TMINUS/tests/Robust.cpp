// Robust (built by hand, not by CMake): g++ -O2 -std=c++17 -I ../Source Robust.cpp. The engine on its own: every stage at full at several sample rates and block sizes, odd input (silence, DC, full-scale noise, a NaN burst), markers on all three AT ZERO kinds
#include "TMinusDSP.h"
#include <chrono>
#include <cstdio>
#include <cmath>
#include <vector>
int main()
{
    int bad = 0;
    for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    for (int bs : { 1, 33, 512, 4096 })
    for (int mode : { 0, 1, 2 })
    {
        tminus::Engine e; e.prepare (sr, bs);
        tminus::Settings s; s.filter = 1; s.space = 1; s.width = -1; s.grit = 1; s.rise = 1; s.dryFade = 1; s.dim = 1; s.phaser = 1; s.flanger = 1; s.pitch = 1; s.rollMax = 4;
        s.echo = 1; s.echoTime = 4; s.noisePan = 1; s.toneWave = 1; s.slope = 48; s.tone = 1; s.noise = 1; s.curve[0] = -6; s.curve[3] = 6;
        e.setSettings (s);
        tminus::Marker m[3]; m[0] = { 16.0, 0, 1, 0 }; m[1] = { 32.0, 1, 2, 1 }; m[2] = { 48.0, 2, 0, 2 };
        e.setMarkers (m, 3);
        const int total = (int) (sr * 20); std::vector<float> L (bs), R (bs); uint32_t z = 7; double peak = 0; bool finite = true;
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < total; i += bs)
        {
            const int n = std::min (bs, total - i);
            for (int k = 0; k < n; ++k)
            {
                const int at = i + k; z = z * 1664525u + 1013904223u; float v = ((z >> 8) / 16777216.0f - 0.5f) * 2.0f;
                if (at < sr * 2) v = 0;                                  // silence
                else if (at < sr * 3) v = 0.9f;                          // DC
                else if (at > sr * 9 && at < sr * 9 + 64) v = std::nanf ("");   // a NaN burst (the processor cleans these; the engine must survive them)
                L[k] = R[k] = v;
            }
            tminus::Transport tp; tp.has = true; tp.playing = i > sr; tp.bpm = 174; tp.ppq = i / sr * 174 / 60; tp.num = 4; tp.den = 4;
            const double th = std::fmod (i / sr, 7.0) / 6.0;                       // THRUST ramps up and falls back, over and over
            e.process (L.data(), R.data(), n, std::min (1.0, th), mode, tp);
            for (int k = 0; k < n; ++k) { if (! std::isfinite (L[k]) || ! std::isfinite (R[k])) { if (i + k > sr * 9 + 64 + sr * 10) finite = false; } else peak = std::max (peak, (double) std::abs (L[k])); }
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const bool ok = finite && peak < 4.0;
        if (! ok) ++bad;
        if (! ok || (bs == 512 && mode == 0)) std::printf ("%s  %6.0f Hz  block %4d  mode %d  peak %.2f  %s  %.1f%% of one core\n", ok ? "ok  " : "BAD ", sr, bs, mode, peak, finite ? "finite" : "NOT FINITE after the NaN burst", 100 * secs / 20.0);
    }
    std::printf (bad ? "%d BAD\n" : "ALL OK\n", bad);
}
