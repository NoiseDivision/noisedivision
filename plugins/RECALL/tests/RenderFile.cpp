// RenderFile in.raw out.raw [name=value ...] : one sound through the engine. Raw 32-bit float stereo at 48 kHz in and out; 3 s of tail are added.
// Names: style time fb wet dry clear throw under ring gap tail reverse age right swing accent pingpong width lowcut highcut drive gain
#include "../Source/RecallDSP.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace recall;
int main (int argc, char** argv)
{
    if (argc < 3) return 1; const double SR = 48000;
    FILE* f = std::fopen (argv[1], "rb"); if (! f) return 2; std::vector<float> in; float buf[4096]; size_t n;
    while ((n = std::fread (buf, 4, 4096, f)) > 0) in.insert (in.end(), buf, buf + n); std::fclose (f);
    Params p; double gain = 1.0;
    for (int i = 3; i < argc; ++i)
    {
        const std::string a (argv[i]); const auto eq = a.find ('='); if (eq == std::string::npos) continue; const std::string k = a.substr (0, eq); const double v = std::atof (a.substr (eq + 1).c_str());
        if (k == "style") p.style = (int) v; else if (k == "time") p.timeSec = v; else if (k == "fb") p.feedback = v; else if (k == "wet") p.wet = v; else if (k == "dry") p.dry = v; else if (k == "clear") p.clear = v;
        else if (k == "throw") p.throwMode = (int) v; else if (k == "gap") p.throwGap = v; else if (k == "tail") p.throwTail = v; else if (k == "reverse") p.reverse = v > 0.5; else if (k == "age") p.age = v;
        else if (k == "right") p.rightRatio = v; else if (k == "swing") p.swing = v; else if (k == "accent") p.accent = v; else if (k == "pingpong") p.pingPong = v > 0.5; else if (k == "width") p.width = v;
        else if (k == "lowcut") p.lowCut = v; else if (k == "highcut") p.highCut = v; else if (k == "drive") p.drive = v; else if (k == "gain") gain = v; else if (k == "under") p.throwUnder = v; else if (k == "ring") p.throwRing = v;
    }
    const int N = (int) in.size() / 2 + (int) (3.0 * SR); std::vector<float> L ((size_t) N, 0.0f), R ((size_t) N, 0.0f);
    for (size_t i = 0; i < in.size() / 2; ++i) { L[i] = (float) (in[2 * i] * gain); R[i] = (float) (in[2 * i + 1] * gain); }
    Engine e; e.p = p; e.prepare (SR); for (int i = 0; i < N; i += 256) e.process (L.data() + i, R.data() + i, std::min (256, N - i));
    f = std::fopen (argv[2], "wb"); float pk = 0; for (int i = 0; i < N; ++i) { std::fwrite (&L[(size_t) i], 4, 1, f); std::fwrite (&R[(size_t) i], 4, 1, f); pk = std::max (pk, std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i]))); } std::fclose (f);
    std::printf ("%s peak %.1f dBFS\n", argv[2], 20 * std::log10 (pk + 1e-9)); return 0;
}
