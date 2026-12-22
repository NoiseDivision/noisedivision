// BalanceTest: the balance stage measured. g++ -O2 -std=c++17 tests/BalanceTest.cpp -o BalanceTest && ./BalanceTest
#include "../Source/VerdictAnalysis.h"
#include "../Source/VerdictDSP.h"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <random>
using namespace verdict;
static int fails = 0; static const double SR = 48000.0, PI = 3.14159265358979323846;
static void check (bool ok, const char* what, const char* fmt = "", ...) { char b[512] = ""; va_list a; va_start (a, fmt); vsnprintf (b, sizeof b, fmt, a); va_end (a); std::printf ("%s  %s  %s\n", ok ? "ok  " : "FAIL", what, b); if (! ok) ++fails; }
static std::vector<float> pink (int n, unsigned seed, double amp = 0.1)
{
    std::mt19937 r (seed); std::normal_distribution<float> d (0, 1); std::vector<float> x ((size_t) n); double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for (auto& v : x) { const double w = d (r); b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.969 * b2 + w * 0.153852; b3 = 0.8665 * b3 + w * 0.3104856; b4 = 0.55 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.016898; v = (float) (amp * 0.11 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362)); b6 = w * 0.115926; }
    return x;
}
static double bandDb (const std::vector<float>& x, double lo, double hi, size_t from = 0)      // power between lo and hi Hz (Hann, 16384, averaged)
{
    static FFT fft; const int N = 16384; if (fft.n != N) fft.init (N); std::vector<std::complex<float>> b ((size_t) N); double s = 0; int fr = 0; const int k0 = std::max (1, (int) (lo * N / SR)), k1 = std::min (N / 2 - 1, (int) (hi * N / SR));
    for (size_t at = from; at + (size_t) N <= x.size(); at += (size_t) N / 2, ++fr) { for (int i = 0; i < N; ++i) b[(size_t) i] = { x[at + (size_t) i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N)), 0.0f }; fft.run (b); for (int k = k0; k <= k1; ++k) s += std::norm (b[(size_t) k]); }
    return 10 * std::log10 (s / std::max (1, fr) + 1e-20);
}
static double peak (const std::vector<float>& x) { double m = 0; for (float v : x) m = std::max (m, (double) std::abs (v)); return m; }
struct Run { Cutter c; Run() { c.prepare (SR); c.guard.store (false); }
    std::vector<float> go (const std::vector<float>& x, double pos0 = 0, int block = 512, std::vector<float>* right = nullptr)
    { std::vector<float> L = x, R = right ? *right : x; for (size_t i = 0; i < x.size(); i += (size_t) block) { const int n = (int) std::min<size_t> ((size_t) block, x.size() - i); c.process (L.data() + i, R.data() + i, n, pos0 < 0 ? -1.0 : pos0 + i / SR); } if (right) *right = R; return L; } };
static MoveSet oneMove (float hz, float width, float db, bool whole = true) { MoveSet s; s.m[0].on = true; s.m[0].hz = hz; s.m[0].widthOct = width; s.m[0].gainDb = db; s.m[0].whole = whole; return s; }

int main()
{
    const auto x = pink (48000 * 12, 1);
    {   // nothing asked
        Run r; auto y = r.go (x); size_t diff = 0; for (size_t i = 0; i < x.size(); ++i) diff += y[i] != x[i];
        Run r2; r2.c.balance.setMoves (oneMove (2000, 1, -3)); r2.c.balance.on.store (false); auto y2 = r2.go (x); for (size_t i = 0; i < x.size(); ++i) diff += y2[i] != x[i];
        Run r3; r3.c.balance.setMoves (oneMove (2000, 1, -3)); r3.c.balance.amount.store (0); auto y3 = r3.go (x); for (size_t i = 0; i < x.size(); ++i) diff += y3[i] != x[i];
        check (diff == 0, "no verdicts and the controls at rest, switched off, or verdicts at 0 %: output identical to input, to the bit", "(%zu samples differ)", diff);
    }
    {   // one move does what it says
        Run r; r.c.balance.setMoves (oneMove (2000, 1.0f, -3)); auto y = r.go (x); const size_t f = 48000 * 2;
        const double at = bandDb (y, 1900, 2100, f) - bandDb (x, 1900, 2100, f), oct = bandDb (y, 3800, 4200, f) - bandDb (x, 3800, 4200, f), far = bandDb (y, 8000, 9000, f) - bandDb (x, 8000, 9000, f), lowE = bandDb (y, 30, 150, f) - bandDb (x, 30, 150, f);
        check (std::abs (at + 3.0) < 0.4 && std::abs (far) < 0.15 && std::abs (lowE) < 0.02, "a verdict of -3 dB at 2 kHz, one octave wide", "takes %.2f dB at 2 kHz, %.2f dB an octave above, %.2f dB at 8.5 kHz, %.3f dB below 150 Hz", at, oct, far, lowE);
        double shown = 0; for (int b = 0; b < kBalBands; ++b) shown += bellDb (2000, balHz (b), r.c.balance.meters.gainDb[b].load(), SR);
        check (std::abs (shown - at) < 0.25, "the curve the window draws is what the sound gets", "(drawn %.2f dB at 2 kHz, measured %.2f dB)", shown, at);
    }
    {   // nothing before its cause, and what follows a click
        std::vector<float> a ((size_t) 48000, 0.0f), b = a; b[24000] = 0.9f; MoveSet s; const float hz[4] = { 300, 1000, 3000, 8000 }; for (int i = 0; i < 4; ++i) { s.m[i].on = true; s.m[i].hz = hz[i]; s.m[i].widthOct = 1; s.m[i].gainDb = i % 2 ? 3.0f : -3.0f; }
        std::vector<float> lead ((size_t) 48000 * 3, 0.0f); Run r1, r2; r1.c.balance.setMoves (s); r2.c.balance.setMoves (s); r1.go (pink (48000 * 3, 3, 1e-4)); r2.go (pink (48000 * 3, 3, 1e-4)); auto ya = r1.go (a), yb = r2.go (b);
        int first = -1; for (int i = 0; i < 48000; ++i) if (ya[(size_t) i] != yb[(size_t) i]) { first = i; break; } int pk = 0; for (int i = 0; i < 48000; ++i) if (std::abs (yb[(size_t) i] - ya[(size_t) i]) > std::abs (yb[(size_t) pk] - ya[(size_t) pk])) pk = i;
        double tail = 0, lastOver = 0; for (int i = 24001; i < 48000; ++i) { const double d = yb[(size_t) i] - ya[(size_t) i]; tail += d * d; if (std::abs (d) > 0.9e-3) lastOver = (i - 24000) / 48.0; }
        check (first == 24000 && pk == 24000, "a click through four moves (+-3 dB at 300 Hz, 1, 3 and 8 kHz): nothing changes before it, its peak stays where it was", "(first change %d samples early; what follows is %.1f dB under the click in all, below -60 dB after %.1f ms)", 24000 - first, 10 * std::log10 (tail / 0.81 + 1e-20), lastOver);
    }
    {   // the low end
        Run r; r.c.balance.setMoves (oneMove (80, 1.5f, -3)); r.c.balance.tilt.store (-1.0f); r.c.balance.ease.store (1.0f); r.c.balance.lift.store (1.0f); auto y = r.go (x); const size_t f = 48000 * 2;
        const double l1 = bandDb (y, 30, 60, f) - bandDb (x, 30, 60, f), l2 = bandDb (y, 60, 120, f) - bandDb (x, 60, 120, f); double c = 0, a2 = 0, b2 = 0;
        // timing: the low band of the output against the input's
        Svf lpA, lpB; lpA.set (SR, 70, 0.7); lpB.set (SR, 70, 0.7); std::vector<double> xa, ya; for (size_t i = f; i < x.size(); ++i) { xa.push_back (lpA.band (x[i])); ya.push_back (lpB.band (y[i])); }
        int best = 0; double bestC = -1; for (int lag = -40; lag <= 40; ++lag) { c = a2 = b2 = 0; for (size_t i = 100; i + 100 < xa.size(); i += 3) { c += xa[i] * ya[(size_t) ((long) i + lag)]; } if (c > bestC) { bestC = c; best = lag; } }
        check (std::abs (l1) < 0.05 && std::abs (l2) < 0.12 && best == 0, "KEEP LOW END on, with a verdict of -3 dB at 80 Hz, full tilt, EASE and LIFT at 100 %", "30-60 Hz moves %.3f dB, 60-120 Hz %.3f dB; the low end lines up with the input at a shift of %d samples", l1, l2, best);
        Run r2; r2.c.balance.keepLow.store (false); r2.c.balance.setMoves (oneMove (80, 1.5f, -4)); auto y2 = r2.go (x); const double l3 = bandDb (y2, 60, 110, f) - bandDb (x, 60, 110, f);
        check (l3 > -1.9 && l3 < -0.8, "KEEP LOW END off, a verdict of -4 dB at 80 Hz: held to 1.5 dB", "(60-110 Hz moves %.2f dB)", l3);
    }
    {   // movement adds nothing beside a bass note
        std::vector<float> t ((size_t) 48000 * 8); for (size_t i = 0; i < t.size(); ++i) t[i] = (float) (0.3 * std::sin (2 * PI * 100.0 * i / SR) + 0.1 * (0.5 + 0.5 * std::sin (2 * PI * 0.7 * i / SR)) * std::sin (2 * PI * 1000.0 * i / SR) + 0.02 * std::sin (2 * PI * 4000.0 * i / SR));
        Run r; r.c.balance.keepLow.store (false); r.c.balance.ease.store (1.0f); r.c.balance.lift.store (1.0f); auto y = r.go (t); const size_t f = 48000 * 2;
        const double side = std::max (bandDb (y, 60, 90, f), bandDb (y, 112, 160, f)) - bandDb (y, 96, 104, f), side0 = std::max (bandDb (t, 60, 90, f), bandDb (t, 112, 160, f)) - bandDb (t, 96, 104, f);
        check (side < -80 || side < side0 + 3, "EASE and LIFT at 100 % on a 100 Hz tone under a swelling 1 kHz tone (low end unlocked)", "the strongest new sound within 60-160 Hz beside the bass note is %.0f dB under it (input: %.0f dB)", side, side0);
    }
    {   // the live part: eases what dominates, lifts what is buried, leaves an even sound alone
        Run r; r.c.balance.ease.store (1.0f); r.c.balance.lift.store (1.0f); auto y = r.go (x); const size_t f = 48000 * 4; double worst = 0; for (double hz = 200; hz < 12000; hz *= 1.41) worst = std::max (worst, std::abs (bandDb (y, hz / 1.19, hz * 1.19, f) - bandDb (x, hz / 1.19, hz * 1.19, f)));
        // the same noise with a lump at 1 kHz and a hole at 4 kHz
        std::vector<float> z = x; { Svf a, b; a.set (SR, 1000, 1.4); b.set (SR, 4000, 1.4); for (auto& v : z) { const double in = v; v = (float) (in + 1.0 * a.band (in) - 0.5 * b.band (in)); } }
        Run e; e.c.balance.ease.store (1.0f); auto ye = e.go (z); Run l; l.c.balance.lift.store (1.0f); auto yl = l.go (z);
        const double lump = bandDb (ye, 900, 1100, f) - bandDb (z, 900, 1100, f), holeE = bandDb (ye, 3600, 4400, f) - bandDb (z, 3600, 4400, f), hole = bandDb (yl, 3600, 4400, f) - bandDb (z, 3600, 4400, f), lumpL = bandDb (yl, 900, 1100, f) - bandDb (z, 900, 1100, f);
        check (worst < 0.6 && lump < -0.5 && hole > 0.3 && holeE > 0.2 && holeE < 1.6 && std::abs (lumpL) < 0.5, "EASE and LIFT", "even (pink) noise moves %.2f dB at most; a 6 dB lump at 1 kHz: EASE takes %.2f dB of it and brings the 6 dB hole at 4 kHz up %.2f dB; LIFT alone gives the hole back %.2f dB (and moves the lump %.2f dB)", worst, lump, holeE, hole, lumpL);
        std::vector<float> q ((size_t) 48000 * 4, 0.0f); for (auto& v : q) v = 0; auto n = pink (48000 * 4, 9, 2e-5); Run s; s.c.balance.lift.store (1.0f); auto ys = s.go (n); check (std::abs (bandDb (ys, 100, 12000, 48000) - bandDb (n, 100, 12000, 48000)) < 0.05, "LIFT at 100 % on near-silence (-90 dBFS noise): nothing is lifted", "(%.3f dB)", bandDb (ys, 100, 12000, 48000) - bandDb (n, 100, 12000, 48000));
    }
    {   // tilt, and the limits
        Run r; r.c.balance.tilt.store (1.0f); auto y = r.go (x); const size_t f = 48000 * 2; const double hi = bandDb (y, 7000, 9000, f) - bandDb (x, 7000, 9000, f), mid = bandDb (y, 900, 1100, f) - bandDb (x, 900, 1100, f), lo = bandDb (y, 200, 260, f) - bandDb (x, 200, 260, f);
        Run m; MoveSet s; for (int i = 0; i < 4; ++i) { s.m[i].on = true; s.m[i].hz = 3000; s.m[i].widthOct = 1; s.m[i].gainDb = -6; } m.c.balance.setMoves (s); m.c.balance.amount.store (1.5f); auto ym = m.go (x); const double most = bandDb (ym, 2850, 3150, f) - bandDb (x, 2850, 3150, f);
        check (hi > 1.2 && hi < 2.4 && std::abs (mid) < 0.3 && lo < -0.6 && most > -4.6 && most < -3.4, "TILT at +100 %; and four verdicts of -6 dB on one band at 150 %", "tilt: %.2f dB at 8 kHz, %.2f dB at 1 kHz, %.2f dB at 230 Hz; the pile-up is held to %.2f dB", hi, mid, lo, most);
    }
    {   // a move that belongs to a part of the song
        MoveSet s = oneMove (2000, 1, -3, false); s.m[0].parts = 1; s.m[0].from[0] = 4; s.m[0].to[0] = 8; Run r; r.c.balance.setMoves (s); auto y = r.go (x);
        auto seg = [&] (double a, double b) { std::vector<float> ys (y.begin() + (long) (a * SR), y.begin() + (long) (b * SR)), xs (x.begin() + (long) (a * SR), x.begin() + (long) (b * SR)); return bandDb (ys, 1900, 2100) - bandDb (xs, 1900, 2100); };
        size_t same = 0; for (size_t i = 0; i < (size_t) (2.5 * SR); ++i) same += y[i] == x[i]; Run r2; r2.c.balance.setMoves (s); auto y2 = r2.go (x, -1.0); size_t diff = 0; for (size_t i = 0; i < x.size(); ++i) diff += y2[i] != x[i];
        check (same == (size_t) (2.5 * SR) && seg (5.5, 7.5) < -2.5 && std::abs (seg (10, 12)) < 0.05 && diff == 0, "a verdict that belongs to 0:04-0:08", "before: untouched to the bit; inside %.2f dB; after %.2f dB; without a song position it stays out (%zu samples differ)", seg (5.5, 7.5), seg (10, 12), diff);
    }
    {   // left and right alike; peaks; block sizes; CPU
        auto xr = pink (48000 * 12, 2, 0.01); std::vector<float> R = xr; Run r; r.c.balance.ease.store (1.0f); r.c.balance.lift.store (1.0f); r.c.balance.setMoves (oneMove (3000, 1, -3)); auto L = r.go (x, 0, 512, &R); const size_t f = 48000 * 4;
        const double dl = bandDb (L, 2800, 3200, f) - bandDb (x, 2800, 3200, f), dr = bandDb (R, 2800, 3200, f) - bandDb (xr, 2800, 3200, f);
        check (std::abs (dl - dr) < 0.05, "one side ten times louder: both sides get the same gains", "(left %.2f dB, right %.2f dB at 3 kHz)", dl, dr);
        Run a, b; a.c.balance.setMoves (oneMove (3000, 1, -3)); b.c.balance.setMoves (oneMove (3000, 1, -3)); a.c.balance.ease.store (0.5f); b.c.balance.ease.store (0.5f); auto ya = a.go (x, 0, 512), yb = b.go (x, 0, 64); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, (double) std::abs (ya[i] - yb[i]));
        check (d < 1e-6, "blocks of 512 against blocks of 64", "largest difference %.1e", d);
        Run g; g.c.guard.store (true); g.c.balance.setMoves (oneMove (3000, 1.5f, 3)); g.c.balance.tilt.store (1.0f); auto y1 = g.go (x), y2 = g.go (x); Run u; u.c.balance.setMoves (oneMove (3000, 1.5f, 3)); u.c.balance.tilt.store (1.0f); auto y0 = u.go (x);
        check (peak (y2) <= peak (x) * 1.0005, "a lift of 3 dB at 3 kHz with full bright tilt, and the peak guard", "without the guard the peak rises %.2f dB; with it %.2f dB the first time through, %.2f dB the second (output turned down %.2f dB)", 20 * std::log10 (peak (y0) / peak (x)), 20 * std::log10 (peak (y1) / peak (x)), 20 * std::log10 (peak (y2) / peak (x)), -g.c.guardWork.load());
        Run c; c.c.balance.setMoves (oneMove (3000, 1, -3)); c.c.balance.ease.store (1.0f); c.c.balance.lift.store (1.0f); c.c.balance.tilt.store (0.5f); c.c.balance.keepLow.store (false); const auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 5; ++k) c.go (x);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); check (sec / 60.0 < 0.08, "everything on, all eighteen bands working", "%.1f %% of one core at 48 kHz", 100 * sec / 60.0);
    }
    {   // rough input
        Run r; r.c.balance.ease.store (1.0f); r.c.balance.lift.store (1.0f); r.c.balance.tilt.store (-1.0f); r.c.balance.keepLow.store (false); r.c.balance.setMoves (oneMove (500, 2, 4)); std::mt19937 g (4); bool fin = true; double pk = 0;
        for (double srr : { 22050.0, 44100.0, 96000.0, 192000.0 }) { r.c.prepare (srr); for (int k = 0; k < 300; ++k) { std::vector<float> L (257), R (257); for (auto& v : L) v = (float) ((g() % 2000) / 1000.0 - 1.0) * (k % 50 == 7 ? 1e6f : 1.0f); R = L; if (k % 60 == 3) std::fill (L.begin(), L.end(), 0.0f); r.c.process (L.data(), R.data(), 257, k % 9 ? k * 0.1 : -1.0); if (k % 50 != 7 && k % 50 != 8) for (float v : L) { fin = fin && std::isfinite (v); pk = std::max (pk, (double) std::abs (v)); } else for (float v : L) fin = fin && std::isfinite (v); } }
        check (fin, "four sample rates, +120 dB bursts, silence, position jumps", "every sample finite");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails); return fails ? 1 : 0;
}
