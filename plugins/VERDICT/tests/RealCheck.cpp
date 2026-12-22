// The analysis on a real recording: as it is, and with resonances planted in it.
//   RealCheck file.wav [vocal|bass|mix|drums] [hz q dB]...
#include "../Source/VerdictAnalysis.h"
#include "Material.h"
#include <cstring>
#include <fstream>
using namespace verdict;
static bool readWav (const char* path, std::vector<float>& mono, double& sr)
{
    std::ifstream f (path, std::ios::binary); if (! f) return false; std::vector<char> d ((std::istreambuf_iterator<char> (f)), {}); if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) != 0) return false;
    size_t p = 12; int ch = 2, bits = 16, fmt = 1; sr = 44100;
    while (p + 8 <= d.size())
    {
        uint32_t len; std::memcpy (&len, &d[p + 4], 4);
        if (std::memcmp (&d[p], "fmt ", 4) == 0) { uint16_t a, c, b; uint32_t r; std::memcpy (&a, &d[p + 8], 2); std::memcpy (&c, &d[p + 10], 2); std::memcpy (&r, &d[p + 12], 4); std::memcpy (&b, &d[p + 22], 2); fmt = a; ch = c; sr = r; bits = b; if (a == 0xFFFE && len >= 26) { uint16_t sub; std::memcpy (&sub, &d[p + 32], 2); fmt = sub; } }
        if (std::memcmp (&d[p], "data", 4) == 0)
        {
            const size_t bytes = bits / 8, n = std::min<size_t> (len, d.size() - p - 8) / (bytes * ch); mono.resize (n);
            for (size_t i = 0; i < n; ++i) { double s = 0; for (int c = 0; c < ch; ++c) { const char* q = &d[p + 8 + (i * ch + c) * bytes]; double v = 0; if (fmt == 3 && bits == 32) { float x; std::memcpy (&x, q, 4); v = x; } else if (bits == 16) { int16_t x; std::memcpy (&x, q, 2); v = x / 32768.0; } else if (bits == 24) { int32_t x = (uint8_t) q[0] | ((uint8_t) q[1] << 8) | ((int8_t) q[2] << 16); v = x / 8388608.0; } else if (bits == 32) { int32_t x; std::memcpy (&x, q, 4); v = x / 2147483648.0; } s += v; } mono[i] = (float) (s / ch); }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}
int main (int argc, char** argv)
{
    std::vector<float> x; double sr; if (argc < 2 || ! readWav (argv[1], x, sr)) { std::printf ("cannot read\n"); return 1; }
    const std::string kind = argc > 2 ? argv[2] : "vocal"; std::printf ("%s: %.1f s at %.0f Hz\n", argv[1], x.size() / sr, sr);
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<float> y = x; std::vector<double> planted;
        if (pass == 1) { if (argc < 6) break; for (int a = 3; a + 2 < argc; a += 3) { material::Peak f; f.set (sr, std::atof (argv[a]), std::atof (argv[a + 1]), std::atof (argv[a + 2])); for (auto& v : y) v = (float) f.tick (v); planted.push_back (std::atof (argv[a])); } }
        Analyzer an; an.prepare (sr, x.size() / sr + 2); an.setPosition (0); an.push (y.data(), (int) y.size()); Settings st; st.maxExhibits = 24; st.expectHits = kind == "drums"; if (kind == "bass") st.maxHz = 3000;
        auto ex = an.verdict (st); std::printf (pass == 0 ? "as it is: %zu finds\n" : "with the plants: %zu finds\n", ex.size());
        for (auto& e : ex) { bool hit = false; for (double p : planted) if (std::abs (1200 * std::log2 (e.freq / p)) < 70) hit = true; std::printf ("  %s %s %8.1f Hz  %3.0f %%  gain %4.1f dB  Q %4.1f  notes %2d  %s%.0f-%.0f s (%zu part%s)  | %s\n", hit ? "PLANT" : "     ", e.confidence >= lineFor (e.freq, 0.75) ? "CUT " : "    ", e.freq, e.confidence * 100, (double) e.prominenceDb, (double) e.q, e.contexts, e.loose ? "loose " : "", (double) e.sections.front().from, (double) e.sections.back().to, e.sections.size(), e.sections.size() == 1 ? "" : "s", e.reason.c_str()); }
    }
}
