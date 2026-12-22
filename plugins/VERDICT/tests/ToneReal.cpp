// ToneReal song.wav [line%] [ease% lift% tilt%]: the verdicts on a recording's tone, and what the balance stage then does to it (measured).
#include "../Source/VerdictTone.h"
#include "../Source/VerdictDSP.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
using namespace verdict;
static bool readWav (const char* path, std::vector<float>& L, std::vector<float>& R, double& sr)
{
    std::ifstream f (path, std::ios::binary); if (! f) return false; std::vector<char> d ((std::istreambuf_iterator<char> (f)), {}); if (d.size() < 44) return false; size_t p = 12; int ch = 2, bits = 16, fmt = 1; sr = 44100;
    while (p + 8 <= d.size())
    {
        uint32_t len; std::memcpy (&len, &d[p + 4], 4);
        if (std::memcmp (&d[p], "fmt ", 4) == 0) { uint16_t a, c, b; uint32_t r; std::memcpy (&a, &d[p + 8], 2); std::memcpy (&c, &d[p + 10], 2); std::memcpy (&r, &d[p + 12], 4); std::memcpy (&b, &d[p + 22], 2); fmt = a; ch = c; sr = r; bits = b; if (a == 0xFFFE && len >= 26) { uint16_t sub; std::memcpy (&sub, &d[p + 32], 2); fmt = sub; } }
        if (std::memcmp (&d[p], "data", 4) == 0)
        {
            const size_t bytes = (size_t) bits / 8, n = std::min<size_t> (len, d.size() - p - 8) / (bytes * (size_t) ch); L.resize (n); R.resize (n);
            for (size_t i = 0; i < n; ++i) for (int c = 0; c < std::min (2, ch); ++c) { const char* q = &d[p + 8 + (i * (size_t) ch + (size_t) c) * bytes]; double v = 0; if (fmt == 3 && bits == 32) { float x; std::memcpy (&x, q, 4); v = x; } else if (bits == 16) { int16_t x; std::memcpy (&x, q, 2); v = x / 32768.0; } else if (bits == 24) { int32_t x = (uint8_t) q[0] | ((uint8_t) q[1] << 8) | ((int8_t) q[2] << 16); v = x / 8388608.0; } else if (bits == 32) { int32_t x; std::memcpy (&x, q, 4); v = x / 2147483648.0; } (c == 0 ? L : R)[i] = (float) v; if (ch == 1) R[i] = (float) v; }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}
static double bandDb (const std::vector<float>& x, double lo, double hi, double sr)
{
    static FFT fft; const int N = 16384; if (fft.n != N) fft.init (N); std::vector<std::complex<float>> b ((size_t) N); double s = 0; int fr = 0; const int k0 = std::max (1, (int) (lo * N / sr)), k1 = std::min (N / 2 - 1, (int) (hi * N / sr));
    for (size_t at = 0; at + (size_t) N <= x.size(); at += (size_t) N, ++fr) { for (int i = 0; i < N; ++i) b[(size_t) i] = { x[at + (size_t) i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N)), 0.0f }; fft.run (b); for (int k = k0; k <= k1; ++k) s += std::norm (b[(size_t) k]); }
    return 10 * std::log10 (s / std::max (1, fr) + 1e-20);
}
int main (int argc, char** argv)
{
    std::vector<float> L, R; double sr; if (argc < 2 || ! readWav (argv[1], L, R, sr)) { std::printf ("cannot read\n"); return 1; }
    const double line = argc > 2 ? atof (argv[2]) / 100.0 : 0.75; const size_t n = L.size(); std::vector<float> mono (n); for (size_t i = 0; i < n; ++i) mono[i] = 0.5f * (L[i] + R[i]);
    Analyzer an; an.prepare (sr, n / sr + 2); an.setPosition (0); an.push (mono.data(), (int) n); PeakLog pk; pk.prepare (sr); for (size_t i = 0; i < n; i += 4096) pk.process (L.data() + i, R.data() + i, (int) std::min<size_t> (4096, n - i), (int64_t) i);
    const ToneReport rep = toneVerdict (an, pk, true);
    std::printf ("%.1f s, %d peak events, highest true peak %.2f dBTP\nthe song's curve against the range (dB; + above the top, - below the bottom, . inside):\n", n / sr, rep.peakEvents, rep.maxTruePk);
    for (int i = kToneFirst; i <= kToneLast; ++i) { const float z = rep.curve[(size_t) i], d = z > kRangeHi[i] ? z - kRangeHi[i] : z < kRangeLo[i] ? z - kRangeLo[i] : 0; std::printf ("  %6.0f Hz  %+6.1f  [%+5.1f .. %+5.1f]  %s\n", kToneHz[i], z, kRangeLo[i], kRangeHi[i], d == 0 ? "." : (std::to_string (d).substr (0, d < 0 ? 4 : 3)).c_str()); }
    MoveSet set; int mi = 0;
    for (auto& t : rep.finds)
    {
        const bool pass = line <= 1.0 && t.gainDb != 0 && t.confidence >= (float) lineFor (t.hz, line);      // (a line over 100: no moves, the controls alone)
        std::printf ("%3.0f %%  %-34s %s %s%s\n", 100 * t.confidence, t.title.c_str(), t.reason.c_str(), t.advice.c_str(), t.gainDb == 0 ? "  [a note]" : pass ? "" : "  [below the line]");
        if (t.gainDb != 0) std::printf ("        move: %+.1f dB around %.0f Hz, %.1f octaves wide, %s%s\n", t.gainDb, t.hz, t.widthOct, t.whole ? "all song" : "in its parts", pass ? "  -> MADE" : "");
        if (pass && mi < kMaxMoves) { auto& m = set.m[mi++]; m.on = true; m.hz = (float) t.hz; m.widthOct = t.widthOct; m.gainDb = t.gainDb; m.whole = t.whole; m.parts = 0; if (! t.whole) for (auto& s : t.sections) if (m.parts < kMoveParts) { m.from[m.parts] = s.from - 0.5f; m.to[m.parts] = s.to + 0.5f; ++m.parts; } }
    }
    const float ease = argc > 3 ? (float) atof (argv[3]) / 100 : 0, lift = argc > 4 ? (float) atof (argv[4]) / 100 : 0, tilt = argc > 5 ? (float) atof (argv[5]) / 100 : 0; const bool unlock = argc > 6;
    if (mi == 0 && ease == 0 && lift == 0 && tilt == 0) { std::printf ("\nno moves: the balance stage leaves this recording alone\n"); return 0; }
    auto run = [&] (bool guard, int passes, std::vector<float>& yl, std::vector<float>& yr, float& trim)
    {
        Cutter c; c.prepare (sr); c.guard.store (guard); c.balance.setMoves (set); c.balance.ease.store (ease); c.balance.lift.store (lift); c.balance.tilt.store (tilt); c.balance.keepLow.store (! unlock);
        for (int p = 0; p < passes; ++p) { yl = L; yr = R; for (size_t i = 0; i < n; i += 512) c.process (yl.data() + i, yr.data() + i, (int) std::min<size_t> (512, n - i), i / sr); } trim = c.guardWork.load();
    };
    auto peak = [&] (const std::vector<float>& a, const std::vector<float>& b) { double m = 0; for (size_t i = 0; i < n; ++i) m = std::max ({ m, (double) std::abs (a[i]), (double) std::abs (b[i]) }); return 20 * std::log10 (m + 1e-12); };
    std::vector<float> a, b, g1l, g1r, g2l, g2r; float t0, t1, t2; run (false, 1, a, b, t0); run (true, 1, g1l, g1r, t1); run (true, 2, g2l, g2r, t2);
    std::vector<float> ym (n); for (size_t i = 0; i < n; ++i) ym[i] = 0.5f * (a[i] + b[i]);
    std::printf ("\nwhat the balance stage does (EASE %.0f %%, LIFT %.0f %%, TILT %+.0f %%%s), by third octave, dB:\n ", ease * 100, lift * 100, tilt * 100, unlock ? ", low end unlocked" : "");
    for (int i = kToneFirst; i <= kToneLast; ++i) std::printf (" %s:%+.2f", hzName (kToneHz[i]).c_str(), bandDb (ym, kToneHz[i] / 1.122, kToneHz[i] * 1.122, sr) - bandDb (mono, kToneHz[i] / 1.122, kToneHz[i] * 1.122, sr));
    double e0 = 0, e1 = 0; for (size_t i = 0; i < n; ++i) { e0 += (double) mono[i] * mono[i]; e1 += (double) ym[i] * ym[i]; }
    std::printf ("\n  level %+.2f dB; sample peak in %.2f dBFS; without the guard %+.2f dB; with it %+.2f dB the first time through, %+.2f dB the second (turned down %.2f dB)\n", 10 * std::log10 (e1 / e0), peak (L, R), peak (a, b) - peak (L, R), peak (g1l, g1r) - peak (L, R), peak (g2l, g2r) - peak (L, R), -t2);
    return 0;
}
