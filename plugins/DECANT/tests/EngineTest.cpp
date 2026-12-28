// DECANT's engine on its own (no JUCE): g++ -O2 -std=c++17 -I Source tests/EngineTest.cpp && ./a.out
// With the true stems of a made-up song: the plain gains land exactly, making room takes part of a lift, the song
// keeps its loudness, nothing asked changes nothing. "ALL OK" at the end.
#include "DecantDSP.h"
#include <cstdio>

static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.4f, %.4f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }

static dc::Song song (double sr, double secs, double vocalDb, double bassDb)
{
    dc::Song s; s.sr = sr; s.n = (long) (sr * secs); for (auto& v : s.stem) v.assign ((size_t) (2 * s.n), 0.0f); s.mix.assign ((size_t) (2 * s.n), 0.0f);
    unsigned h = 99; double pb = 0, pc[3] = { 0, 0.2, 0.4 }, pv = 0, pv2 = 0;
    for (long i = 0; i < s.n; ++i)
    {   const double t = i / sr, beat = std::fmod (t, 0.5); h = h * 1664525u + 1013904223u; const double nz = (h >> 8) / 8388608.0 - 1.0;
        const double drums = 0.7 * std::exp (-beat * 18) * std::sin (2 * dc::kPi * (50 + 90 * std::exp (-beat * 40)) * beat) + (std::fmod (t + 0.25, 0.5) < 0.03 ? 0.25 : 0.0) * nz;
        pb += (std::fmod (t, 2.0) < 1.0 ? 55 : 73.4) / sr; pb -= std::floor (pb);
        const double bass = std::pow (10.0, bassDb / 20) * 0.35 * (2 * pb - 1) * (std::fmod (t, 0.25) < 0.2 ? 1.0 : 0.2);
        double other = 0; const double cf[3] = { 330, 415, 494 }; for (int v = 0; v < 3; ++v) { pc[v] += cf[v] / sr; pc[v] -= std::floor (pc[v]); other += 0.08 * std::sin (2 * dc::kPi * pc[v]); }
        const double vf = 220 + 30 * std::sin (dc::kPi * t); pv += vf / sr; pv -= std::floor (pv); pv2 += 5 * vf / sr; pv2 -= std::floor (pv2);
        const double voice = std::fmod (t, 4.0) < 2.8 ? std::pow (10.0, vocalDb / 20) * 0.18 * (0.4 * std::sin (2 * dc::kPi * pv) + 0.6 * std::sin (2 * dc::kPi * pv2)) : 0.0;
        const double part[4] = { drums, bass, other, voice };
        for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c) { const float v = (float) part[k]; s.stem[(size_t) k][(size_t) (2 * i + c)] = v; s.mix[(size_t) (2 * i + c)] += v; } }
    return s;
}
static std::vector<float> render (const dc::Song& s, const dc::Analysis& a, const dc::Plan& p)
{
    std::vector<float> out ((size_t) (2 * s.n)); dc::Renderer r; r.prepare (s.sr); r.setPlan (p, &a);
    std::array<std::vector<float>, 4> b; for (auto& v : b) v.resize (2 * 777);
    for (long pos = 0; pos < s.n; pos += 777)
    {   const int m = (int) std::min (777L, s.n - pos); r.shape (s, pos, m, { b[0].data(), b[1].data(), b[2].data(), b[3].data() });
        for (int i = 0; i < 2 * m; ++i) { double v = s.mix[(size_t) (2 * pos + i)]; for (int k = 0; k < 4; ++k) v += dc::stemGain (p, k) * b[(size_t) k][(size_t) i] - s.stem[(size_t) k][(size_t) (2 * pos + i)]; out[(size_t) (2 * pos + i)] = (float) v; } }
    return out;
}

int main()
{
    const double sr = 44100; const auto bad = song (sr, 20, -3, 2), good = song (sr, 20, 0, 0);
    dc::Analysis ab, ag; ab.run (bad); ag.run (good);
    {   dc::Settings st; st.amount = 0;
        const auto p = dc::decide (bad, ab, ag.now, st, nullptr); const auto out = render (bad, ab, p);
        double d = 0; for (size_t i = 0; i < out.size(); ++i) d = std::max (d, (double) std::abs (out[i] - bad.mix[i]));
        check (d < 1e-6, "amount 0: the output is the song", d); }
    {   dc::Settings st; st.amount = 1; st.makeRoom = false; st.gentleEq = false;
        const auto p = dc::decide (bad, ab, ag.now, st, nullptr); const auto out = render (bad, ab, p);
        double xy = 0, xx = 0; for (size_t i = 0; i < out.size(); ++i) { xy += (double) out[i] * good.mix[i]; xx += (double) out[i] * out[i]; }
        const double k = xy / xx;                                  // the loudness is kept, so compare at the same level
        double e = 0, d = 0; for (size_t i = 0; i < out.size(); ++i) { e += (double) good.mix[i] * good.mix[i]; d += (k * out[i] - good.mix[i]) * (k * out[i] - good.mix[i]); }
        check (std::abs (p.gainDb[3] - p.gainDb[0] - 3) < 0.05 && std::abs (p.gainDb[1] - p.gainDb[0] + 2) < 0.05, "plain gains: vocals +3, bass -2 (true stems)", p.gainDb[3] - p.gainDb[0], p.gainDb[1] - p.gainDb[0]);
        check (10 * std::log10 (e / d) > 35, "plain gains: the output matches the well-balanced song (at equal level)", 10 * std::log10 (e / d)); }
    {   dc::Settings st; st.amount = 1; st.makeRoom = true; st.roomLimitDb = 3; st.gentleEq = false;
        const auto p = dc::decide (bad, ab, ag.now, st, nullptr); const auto out = render (bad, ab, p);
        check (p.roomDb[3] > 0 && p.roomGotDb[3] > 0.5 && p.gainDb[3] - p.gainDb[0] < 2.7, "making room: the vocals' boost shrinks", p.roomGotDb[3], p.gainDb[3] - p.gainDb[0]);
        check (std::abs (p.heardDb[3] - p.heardDb[0] - 3) < 0.5, "making room: the vocals are still heard about 3 dB up", p.heardDb[3] - p.heardDb[0]);
        dc::Measure mo; std::array<const float*, 4> st4 { bad.stem[0].data(), bad.stem[1].data(), bad.stem[2].data(), bad.stem[3].data() };
        mo.run (out.data(), st4, bad.n, sr); const double one[4] = { 1, 1, 1, 1 };
        check (std::abs (mo.levels (one).mix - ab.m.levels (one).mix) < 0.3, "making room: the song keeps its loudness", mo.levels (one).mix - ab.m.levels (one).mix);
        bool fin = true; for (float x : out) fin = fin && std::isfinite (x); check (fin, "making room: finite output"); }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
