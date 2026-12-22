// The cutting engine on a real recording (measured only, nothing is written out):  CutReal file.wav hz q dB mode [hz q dB mode ...]
#include "../Source/VerdictDSP.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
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
int main (int argc, char** argv)
{
    std::vector<float> L, R; double sr; if (argc < 6 || ! readWav (argv[1], L, R, sr)) { std::printf ("cannot read\n"); return 1; }
    const auto l0 = L, r0 = R; Cutter e; e.prepare (sr); Cutter ng; ng.prepare (sr); ng.guard = false; CutSet s; int k = 0; for (int a = 2; a + 3 < argc && k < kMaxCuts; a += 4) { CutSpec c; c.on = true; c.freq = std::atof (argv[a]); c.q = (float) std::atof (argv[a + 1]); c.depthDb = (float) std::atof (argv[a + 2]); c.mode = std::atoi (argv[a + 3]); s.c[k++] = c; } e.setCuts (s); ng.setCuts (s); auto LN = l0, RN = r0; for (size_t i = 0; i < LN.size(); i += 256) ng.process (LN.data() + i, RN.data() + i, (int) std::min<size_t> (256, LN.size() - i), -1.0);
    double worstOpen[kMaxCuts] = {}; for (size_t i = 0; i < L.size(); i += 256) { e.process (L.data() + i, R.data() + i, (int) std::min<size_t> (256, L.size() - i), -1.0); for (int j = 0; j < k; ++j) worstOpen[j] = std::min (worstOpen[j], (double) e.meters.cutDb[j].load()); }
    double pi = 0, po = 0, ei = 0, eo = 0; for (size_t i = 0; i < L.size(); ++i) { pi = std::max (pi, (double) std::max (std::abs (l0[i]), std::abs (r0[i]))); po = std::max (po, (double) std::max (std::abs (L[i]), std::abs (R[i]))); ei += (double) l0[i] * l0[i] + (double) r0[i] * r0[i]; eo += (double) L[i] * L[i] + (double) R[i] * R[i]; }
    // the hits: the 3 ms before each sudden rise must be untouched in level; count how much they change
    double pre = 0, preIn = 0; int hits = 0; double fast = 0, slow = 0; const int w = (int) (0.003 * sr);
    for (size_t i = (size_t) w; i + 1 < L.size(); ++i) { const double a = std::abs (0.5 * (l0[i] + r0[i])); fast += 0.01 * (a - fast); slow += 0.0005 * (a - slow); if (fast > 4 * slow + 0.01 && (hits == 0 || true)) { ++hits; for (int j = 1; j <= w; ++j) { pre += std::pow (L[i - (size_t) j] - l0[i - (size_t) j], 2); preIn += std::pow (l0[i - (size_t) j], 2); } i += (size_t) (0.1 * sr); fast = slow = a; } }
    std::printf ("%s: %.1f s, %d cuts\n  sample peak in %.2f dBFS, out %.2f dBFS (change %+.2f dB); level change %+.2f dB; %d hits found, the 3 ms before them differ from the input by %.1f dB of themselves\n", argv[1], L.size() / sr, k, 20 * std::log10 (pi), 20 * std::log10 (po), 20 * std::log10 (po / pi), 10 * std::log10 (eo / ei), hits, 10 * std::log10 ((pre + 1e-30) / (preIn + 1e-30)));
    { double pn = 0; for (size_t i = 0; i < L.size(); ++i) pn = std::max (pn, (double) std::max (std::abs (LN[i]), std::abs (RN[i])));
      auto L2 = l0, R2 = r0; for (size_t i = 0; i < L2.size(); i += 256) e.process (L2.data() + i, R2.data() + i, (int) std::min<size_t> (256, L2.size() - i), -1.0); double p2 = 0; for (size_t i = 0; i < L2.size(); ++i) p2 = std::max (p2, (double) std::max (std::abs (L2[i]), std::abs (R2[i])));
      std::printf ("  without the peak guard the peak would be %.2f dBFS (%+.2f dB); with it, first time through %.2f dBFS (%+.2f dB), second time through %.2f dBFS (%+.2f dB), the output turned down by %.2f dB\n", 20 * std::log10 (pn), 20 * std::log10 (pn / pi), 20 * std::log10 (po), 20 * std::log10 (po / pi), 20 * std::log10 (p2), 20 * std::log10 (p2 / pi), -(double) e.guardWork.load()); }
    for (int j = 0; j < k; ++j) std::printf ("  cut %d: %.0f Hz, opened to %.1f dB at most\n", j + 1, s.c[j].freq, worstOpen[j]);
}
