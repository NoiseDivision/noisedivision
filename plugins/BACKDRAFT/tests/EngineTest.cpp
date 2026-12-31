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
        for (int i = 0; i < 25; ++i)
        {   bd::Params q; q.type = i % 3; q.bars = std::array<double, 5> { 0.5, 1, 2, 4, 8 }[(size_t) (rng.next() % 5)]; q.bpm = 70 + 110 * rng.uni(); q.tune = (float) (24 * rng.bi()); q.trimA = (float) (0.4 * rng.uni()); q.trimB = (float) (q.trimA + 0.6 * rng.uni());
            q.rise = (float) (12 + 48 * rng.uni()); q.tone = (float) rng.uni(); q.grain = (float) rng.uni(); q.shimmer = (float) rng.uni(); q.hit = (float) rng.uni(); q.echo = rng.uni() < 0.7; q.echoBeats = std::array<double, 4> { 0.25, 0.5, 0.75, 1 }[(size_t) (rng.next() % 4)]; q.speed = (int) (rng.next() % 3); q.forward = rng.uni() < 0.5;
            for (auto& l : q.lane) { l = { (float) rng.uni(), (float) rng.uni(), (float) rng.bi() }; }
            q.drop = (int) (rng.next() % 4); q.hitDb = (float) (6 * rng.bi()); q.hitHz = (float) (25 + 75 * rng.uni()); q.punch = (float) rng.uni(); q.hitSecs = (float) (0.2 + 5 * rng.uni()); q.noise = (float) rng.uni(); q.verb = (float) rng.uni(); q.verbSecs = (float) (0.2 + 9 * rng.uni()); q.delay = (float) rng.uni(); q.delayBeats = (float) (0.25 + 1.75 * rng.uni()); q.delayFeed = (float) (0.95 * rng.uni());
            for (auto& f : q.fx) { f = { rng.uni() < 0.5, std::array<double, 4> { 0.5, 2, 8, 32 }[(size_t) (rng.next() % 4)], (float) rng.uni(), (float) rng.uni(), (float) rng.uni(), (float) rng.uni() }; }
            q.noiseType = i % 3; q.noiseDb = (float) (-15 + 21 * rng.uni()); for (auto& l : q.lane) { l.dots = (int) (rng.next() % (bd::kMaxDots + 1)); float at = 0; for (int d = 0; d < l.dots; ++d) { at += (float) (rng.uni() / (l.dots + 1)); l.dot[(size_t) d] = { at, (float) rng.uni(), (float) rng.bi() }; } }
            q.dropDb = (float) (6 * rng.bi()); q.outDb = (float) (12 * rng.bi()); q.seed = (std::uint32_t) i;
            const auto s0 = std::chrono::steady_clock::now(); const auto x = bd::render (c, 44100, q, sr); slow = std::max (slow, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - s0).count());
            for (auto& ch : x.audio) for (float v : ch) { if (! std::isfinite (v)) fine = false; worst = std::max (worst, (double) std::abs (v)); } }
        check (fine && worst <= 0.981, "25 random settings: finite, never over (peak, slowest ms)", worst, slow);
        // the echoes: on the grid, closer together towards the drop
        const auto g = bd::echoGrid (8, 1, 2); check (g.size() == 4 + 0 + 8 + 4 - 1 && std::abs (g[0] - 0.25) < 1e-9 && std::abs (g.back() - 7) < 1e-9, "echoes: every beat, then 1/2, then 1/4 before the drop", (double) g.size(), g.back());
        p.hit = 0; p.echo = true; p.echoBeats = 1; p.speed = 0; p.echoDb = 6; p.rise = 12; r = bd::render (c, 44100, p, sr); double on = 0; for (double e : r.echoAt) { const double b = e * 8; on = std::max (on, std::abs (b - std::round (b))); } check (r.echoAt.size() == 7 && on < 1e-4, "echoes: each one on its beat", (double) r.echoAt.size(), on);
        p.echo = false; p.lane[bd::Pitch] = { 0.25f, 0.5f, 0 }; r = bd::render (c, 44100, p, sr); check ((long) r.audio[0].size() == want, "PITCH an octave up over the length: still exactly 2 bars");
        p.type = bd::Downlifter; p.lane[bd::Pitch] = { 0.5f, 0.5f, 0 }; r = bd::render (c, 44100, p, sr); check (db (r, 0.02, 0.12) > db (r, 0.85, 0.95) + 6 && r.dropAt == 0, "DOWNLIFTER: from the drop down", db (r, 0.02, 0.12), db (r, 0.85, 0.95));
        {   // at the drop: the impact alone has nothing of the sample in it; BOTH has the sample at the pitch it is tuned to
            bd::Params q; q.echo = false; q.rise = 60; q.verb = 0; q.delay = 0; q.drop = bd::Impact; const auto a = bd::render (c, 44100, q, sr), a2 = bd::render (chops[(k + 1) % chops.size()], 44100, q, sr); double d1 = 0;
            for (size_t i = (size_t) a.dropAt; i < std::min (a.audio[0].size(), a2.audio[0].size()); ++i) d1 = std::max (d1, (double) std::abs (a.audio[0][i] - a2.audio[0][i]));
            check (d1 < 1e-5, "IMPACT alone: the same whatever the sample is", d1);
            q.noise = 0; q.punch = 0; q.hitDb = -24; q.drop = bd::TheSample; const auto s = bd::render (c, 44100, q, sr); q.drop = bd::Both; const auto b = bd::render (c, 44100, q, sr); double xy = 0, xx = 0, yy = 0; bd::Svf h1, h2; h1.set (300, sr, 0.7); h2.set (300, sr, 0.7);
            for (long i = 0; i < (long) (0.15 * sr); ++i) { const double u = h1.high (s.audio[0][(size_t) (s.dropAt + i)]), v = h2.high (b.audio[0][(size_t) (b.dropAt + i)]); xy += u * v; xx += u * u; yy += v * v; }
            check (xy / std::sqrt (xx * yy) > 0.98, "BOTH: the sample at the drop is the tuned sample itself (likeness)", xy / std::sqrt (xx * yy));
            for (int what : { (int) bd::TheSample, (int) bd::Impact, (int) bd::Both })
            {   bd::Params w; w.echo = false; w.rise = 60; w.drop = what; w.hitSecs = 0.3f; w.verb = 0; w.delay = 0.5f; w.delayBeats = 2; w.delayFeed = 0.5f; const auto e = bd::render (c, 44100, w, sr); const long g = std::lround (2 * 60.0 / 128 * sr);
                auto pk = [&] (const bd::Result& x, double from, double to) { double m = 1e-9; for (auto& ch : x.audio) for (long i = x.dropAt + (long) (from * sr); i < std::min ((long) ch.size(), x.dropAt + (long) (to * sr)); ++i) m = std::max (m, (double) std::abs (ch[(size_t) i])); return m; };
                const double T = (double) g / sr, quiet = pk (e, T - 0.1, T - 0.005), e1 = pk (e, T, T + 0.3), e2 = pk (e, 2 * T, 2 * T + 0.3); check (quiet < 0.02 && e1 > 0.03 && e2 < 0.75 * e1 && e2 > 0.2 * e1, what == bd::TheSample ? "DROP DELAY on the sample: echoes on the grid, each quieter" : what == bd::Impact ? "DROP DELAY on the impact" : "DROP DELAY on both", e1, e2);
                w.delay = 0; w.verb = 1; w.verbSecs = 4; const auto v = bd::render (c, 44100, w, sr); auto lev = [&] (double from, double to) { double s = 1e-20; for (long i = (long) (from * sr); i < (long) (to * sr); ++i) s += std::pow (v.audio[0][(size_t) (v.dropAt + i)], 2); return 10 * std::log10 (s); };
                check (std::abs (lev (1, 1.3) - lev (2, 2.3) - 15) < 7, "DROP REVERB: 4 s long dies away about 15 dB a second (measured)", lev (1, 1.3) - lev (2, 2.3)); }
            bd::Params f; f.echo = false; const auto plain = bd::render (c, 44100, f, sr);
            for (int x = 0; x < bd::kFx; ++x)
            {   f.fx = {}; f.fx[(size_t) x] = { true, 4, 0.7f, 0.4f, 0.7f, 1 }; const auto r1 = bd::render (c, 44100, f, sr);
                auto apart = [&] (double from, double to) { double e = 0, d = 1e-20, g = 0, gg = 1e-20; const long A = (long) (from * plain.length), B = (long) (to * plain.length); for (long i = A; i < B; ++i) { g += r1.audio[0][(size_t) i] * plain.audio[0][(size_t) i]; gg += std::pow (plain.audio[0][(size_t) i], 2); } const double m = g / gg;
                    for (long i = A; i < B; ++i) { e += std::pow (r1.audio[0][(size_t) i] - m * plain.audio[0][(size_t) i], 2); d += std::pow (m * plain.audio[0][(size_t) i], 2); } return e / d; };
                check (r1.audio[0].size() == plain.audio[0].size() && apart (0.85, 1) > 4 * apart (0.05, 0.2), x == 0 ? "PHASER with BUILD: little at the start, strong at the drop" : x == 1 ? "CHORUS with BUILD" : "FLANGER with BUILD", apart (0.05, 0.2), apart (0.85, 1)); } }
        {   // the noise layer, on its own: (with noise) - (without) at the same gain, by its spectrum slope
            bd::Params q; q.echo = false; q.bars = 4; q.rise = 6; q.lowCut = 20; q.lane[bd::Filter] = { 1, 1, 0 }; q.lane[bd::Width] = { 0.5f, 0.5f, 0 }; q.noiseDb = 6; bd::Stereo quiet; for (auto& ch : quiet) for (size_t i = 0; i < c[0].size(); ++i) ch.push_back (c[0][i]);
            const auto none = bd::render (quiet, 44100, q, sr);
            for (int t : { bd::White, bd::Pink })
            {   q.noiseType = t; const auto x = bd::render (quiet, 44100, q, sr); auto band = [&] (const bd::Result& v, double hz) { bd::Svf h, l; h.set (hz / 1.2, sr, 0.7); l.set (hz * 1.2, sr, 0.7); double e = 1e-20; for (long i = 0; i < v.length; ++i) { const double z = l.low (h.high (v.audio[0][(size_t) i])); e += z * z; } return 10 * std::log10 (e / hz); };   // (level per Hz)
                const double slope = band (x, 12000) - band (x, 6000); check (std::abs (slope - (t == bd::White ? 0.0 : -3.0)) < 1.5, t == bd::White ? "NOISE white: as much at 12 kHz as at 6 (dB)" : "NOISE pink: 3 dB less an octave (dB)", slope);
                check (band (x, 9000) > band (none, 9000) + 10, "NOISE is there (with, without: dB)", band (x, 9000), band (none, 9000));
                double lr = 0, ll = 1e-20, rr = 1e-20; for (long i = 0; i < x.length; ++i) { const double a = x.audio[0][(size_t) i], b = x.audio[1][(size_t) i]; lr += a * b; ll += a * a; rr += b * b; } check (lr / std::sqrt (ll * rr) < 0.9, "NOISE is wide (how alike left and right are)", lr / std::sqrt (ll * rr)); }
            q.noiseType = bd::White; q.rise = 36; const auto x = bd::render (quiet, 44100, q, sr); check (db (x, 0.88, 0.98) - db (x, 0.05, 0.15) > 22, "NOISE climbs with RISE", db (x, 0.88, 0.98) - db (x, 0.05, 0.15)); }
        {   // dots on a line: it goes through every one; a gate drawn on VOLUME is heard
            bd::Lane l { 0, 1, 0.5f }; l.dot[0] = { 0.3f, 0.9f, 0 }; l.dot[1] = { 0.6f, 0.1f, -0.7f }; l.dots = 2;
            check (std::abs (bd::laneAt (l, 0.3) - 0.9) < 1e-5 && std::abs (bd::laneAt (l, 0.6) - 0.1) < 1e-5 && std::abs (bd::laneAt (l, 0.45) - 0.5) < 1e-5 && bd::laneAt (l, 0) == 0 && bd::laneAt (l, 1) == 1, "DOTS: the line goes through each one");
            bd::Params q; q.echo = false; q.rise = 6; q.lane[bd::Volume] = { 1, 1, 0 }; auto& v = q.lane[bd::Volume]; v.dot[0] = { 0.40f, 1, 0 }; v.dot[1] = { 0.41f, 0, 0 }; v.dot[2] = { 0.60f, 0, 0 }; v.dot[3] = { 0.61f, 1, 0 }; v.dots = 4; const auto x = bd::render (c, 44100, q, sr);
            check (db (x, 0.45, 0.58) < db (x, 0.2, 0.38) - 40 && db (x, 0.65, 0.8) > db (x, 0.2, 0.38) - 3, "DOTS on VOLUME: a hole in the middle", db (x, 0.45, 0.58), db (x, 0.2, 0.38)); }
        p.type = bd::Drone; r = bd::render (c, 44100, p, sr); check (std::abs (db (r, 0.2, 0.4) - db (r, 0.6, 0.8)) < 3, "DRONE: level", db (r, 0.2, 0.4), db (r, 0.6, 0.8)); }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails); return fails != 0;
}
