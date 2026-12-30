// BACKDRAFT's engine on its own: g++ -O2 -std=c++17 -I Source tests/EngineTest.cpp && ./a.out [chop.f32 ...] (raw stereo floats, 44.1 kHz)
#include "BackdraftEngine.h"
#include <chrono>
#include <cstdio>
#include <string>
static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }
static double db (const bd::Result& r, double from, double to) { double e = 1e-20; const long a = (long) (from * r.length), b = (long) (to * r.length); for (auto& c : r.audio) for (long i = a; i < b; ++i) e += c[(size_t) i] * c[(size_t) i]; return 10 * std::log10 (e / (2.0 * std::max (1L, b - a))); }
int main (int argc, char** argv)
{
    std::vector<bd::Stereo> chops; std::vector<std::string> names;
    { bd::Stereo s; for (auto& c : s) for (int i = 0; i < 13000; ++i) c.push_back ((float) (0.5 * std::exp (-i / 5000.0) * (std::sin (2 * bd::kPi * 262 * i / 44100.0) + 0.5 * std::sin (2 * bd::kPi * 1570 * i / 44100.0)))); chops.push_back (s); names.push_back ("made up"); }
    for (int i = 1; i < argc; ++i) if (FILE* f = std::fopen (argv[i], "rb")) { bd::Stereo s; float v[2]; while (std::fread (v, 4, 2, f) == 2) { s[0].push_back (v[0]); s[1].push_back (v[1]); } std::fclose (f); chops.push_back (s); names.push_back (argv[i]); }
    const double sr = 48000;
    for (size_t k = 0; k < chops.size(); ++k)
    {   std::printf ("--- %s\n", names[k].c_str()); const auto& c = chops[k];
        bd::Params p; p.bars = 2; p.bpm = 128; p.echo = false; p.lane[bd::Filter] = { 1, 1, 0 }; p.lane[bd::Width] = { 0.5f, 0.5f, 0 }; p.tone = 1; p.shimmer = 0;
        const auto t0 = std::chrono::steady_clock::now(); auto r = bd::render (c, 44100, p, sr); const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        const long want = std::lround (8 * 60.0 / 128 * sr);
        check ((long) r.audio[0].size() == want && r.dropAt == want, "2 bars at 128 BPM end on the drop, to the sample (render ms)", ms);
        const double a = db (r, 0.05, 0.15), m = db (r, 0.45, 0.55), z = db (r, 0.88, 0.98);
        check (std::abs ((z - a) - 36 * 0.83) < 4 && std::abs ((m - a) - (z - m)) < 5, "RISE 36: a straight climb in dB (start to end, how uneven)", z - a, (m - a) - (z - m));
        check (z > m && m > a && db (r, 0.97, 0.995) > z - 4, "loudest at the drop", db (r, 0.97, 0.995), z);
        for (double bars : { 0.5, 8.0 }) { p.bars = bars; r = bd::render (c, 44100, p, sr); check (std::abs ((db (r, 0.88, 0.98) - db (r, 0.05, 0.15)) - 36 * 0.83) < 6, "the same climb at another length (bars, dB)", bars, db (r, 0.88, 0.98) - db (r, 0.05, 0.15)); }
        p.bars = 2; bool fine = true; double worst = 0, slow = 0; bd::Rng rng (5);
        for (int i = 0; i < 60; ++i)
        {   bd::Params q; q.type = i % 3; q.bars = std::array<double, 5> { 0.5, 1, 2, 4, 8 }[(size_t) (rng.next() % 5)]; q.bpm = 70 + 110 * rng.uni(); q.tune = (float) (24 * rng.bi()); q.trimA = (float) (0.4 * rng.uni()); q.trimB = (float) (q.trimA + 0.6 * rng.uni());
            q.rise = (float) (12 + 48 * rng.uni()); q.tone = (float) rng.uni(); q.grain = (float) rng.uni(); q.shimmer = (float) rng.uni(); q.hit = (float) rng.uni(); q.echo = rng.uni() < 0.7; q.echoBeats = std::array<double, 4> { 0.25, 0.5, 0.75, 1 }[(size_t) (rng.next() % 4)]; q.speed = (int) (rng.next() % 3); q.forward = rng.uni() < 0.5;
            for (auto& l : q.lane) { l = { (float) rng.uni(), (float) rng.uni(), (float) rng.bi() }; }
            q.drop = (int) (rng.next() % 3); q.dropDb = (float) (6 * rng.bi()); q.outDb = (float) (12 * rng.bi()); q.seed = (std::uint32_t) i;
            const auto s0 = std::chrono::steady_clock::now(); const auto x = bd::render (c, 44100, q, sr); slow = std::max (slow, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - s0).count());
            for (auto& ch : x.audio) for (float v : ch) { if (! std::isfinite (v)) fine = false; worst = std::max (worst, (double) std::abs (v)); } }
        check (fine && worst <= 0.981, "60 random settings: finite, never over (peak, slowest ms)", worst, slow);
        // the echoes: on the grid, closer together towards the drop
        const auto g = bd::echoGrid (8, 1, 2); check (g.size() == 4 + 0 + 8 + 4 - 1 && std::abs (g[0] - 0.25) < 1e-9 && std::abs (g.back() - 7) < 1e-9, "echoes: every beat, then 1/2, then 1/4 before the drop", (double) g.size(), g.back());
        p.hit = 0; p.echo = true; p.echoBeats = 1; p.speed = 0; p.echoDb = 6; p.rise = 12; r = bd::render (c, 44100, p, sr); double on = 0; for (double e : r.echoAt) { const double b = e * 8; on = std::max (on, std::abs (b - std::round (b))); } check (r.echoAt.size() == 7 && on < 1e-4, "echoes: each one on its beat", (double) r.echoAt.size(), on);
        p.echo = false; p.lane[bd::Pitch] = { 0.25f, 0.5f, 0 }; r = bd::render (c, 44100, p, sr); check ((long) r.audio[0].size() == want, "PITCH an octave up over the length: still exactly 2 bars");
        p.type = bd::Downlifter; p.lane[bd::Pitch] = { 0.5f, 0.5f, 0 }; r = bd::render (c, 44100, p, sr); check (db (r, 0.02, 0.12) > db (r, 0.85, 0.95) + 6 && r.dropAt == 0, "DOWNLIFTER: from the drop down", db (r, 0.02, 0.12), db (r, 0.85, 0.95));
        p.type = bd::Drone; r = bd::render (c, 44100, p, sr); check (std::abs (db (r, 0.2, 0.4) - db (r, 0.6, 0.8)) < 3, "DRONE: level", db (r, 0.2, 0.4), db (r, 0.6, 0.8)); }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails); return fails != 0;
}
