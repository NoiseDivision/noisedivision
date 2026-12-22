// DemoRender: runs a raw stereo file (32-bit float, interleaved) through TARE's engine with the given settings, for the
// website's before/after players (tools/render/tare_demos.py builds and calls it). No JUCE needed:
//   g++ -O2 -std=c++17 tests/DemoRender.cpp -o DemoRender
//   DemoRender in.f32 out.f32 rate [width=140] [bassOn=1] [bassHz=150] [bassMode=3] [monitor=1..4] [dim=1] [hear=1]
#include "../Source/TareDSP.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "DemoRender in.f32 out.f32 rate [id=value ...]\n"); return 1; }
    FILE* f = std::fopen (argv[1], "rb"); if (! f) return 2; std::vector<float> x; float buf[4096]; size_t got;
    while ((got = std::fread (buf, sizeof (float), 4096, f)) > 0) x.insert (x.end(), buf, buf + got); std::fclose (f);
    const double sr = std::atof (argv[3]); const int n = (int) (x.size() / 2);
    tare::Engine e; e.prepare (sr, 512); auto& p = e.p;
    for (int i = 4; i < argc; ++i)
    {
        const std::string a = argv[i]; const auto eq = a.find ('='); if (eq == std::string::npos) return 3; const std::string k = a.substr (0, eq); const double v = std::atof (a.c_str() + eq + 1);
        if (k == "width") p.width = v * 0.01; else if (k == "bassOn") p.bassOn = v > 0.5; else if (k == "bassHz") p.bassHz = v; else if (k == "bassMode") p.bassMode = (int) v;
        else if (k == "monitor") p.monitor = (int) v; else if (k == "dim") p.dim = v > 0.5; else if (k == "hear") p.hearLows = v > 0.5; else { std::fprintf (stderr, "unknown %s\n", k.c_str()); return 3; }
    }
    std::vector<float> L ((size_t) n), R ((size_t) n); for (int i = 0; i < n; ++i) { L[(size_t) i] = x[(size_t) (2 * i)]; R[(size_t) i] = x[(size_t) (2 * i + 1)]; }
    for (int at = 0; at < n; at += 512) e.process (L.data() + at, R.data() + at, std::min (512, n - at));
    for (int i = 0; i < n; ++i) { x[(size_t) (2 * i)] = L[(size_t) i]; x[(size_t) (2 * i + 1)] = R[(size_t) i]; }
    FILE* o = std::fopen (argv[2], "wb"); if (! o) return 4; std::fwrite (x.data(), sizeof (float), x.size(), o); std::fclose (o); return 0;
}
