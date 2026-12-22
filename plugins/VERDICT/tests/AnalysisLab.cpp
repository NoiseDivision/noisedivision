// Runs the analysis over generated material with known answers and prints one line per find and per miss.
//   AnalysisLab <first seed> <how many> [seconds]      -> CSV on stdout (tests/Fit.py and tests/Score.py read it)
//   g++ -O2 -std=c++17 tests/AnalysisLab.cpp -o AnalysisLab
#include "../Source/VerdictAnalysis.h"
#include "Material.h"
#include <cstdlib>
using namespace verdict;
static void line (const char* kind, unsigned seed, const material::Case& c, const material::Plant* p, const Exhibit* e)
{
    static const material::Plant noPlant {}; static const Exhibit noFind {}; const auto& P = p ? *p : noPlant; const auto& E = e ? *e : noFind;
    std::printf ("%s,%d,%d,%d,%.2f,%u,%d,%.0f,%d,%d,%d,%.2f,%.1f,%.1f,%d,%.1f,%.1f,%.1f,", kind, (int) E.high, E.crowd, E.comb, E.pulse, seed, c.type, c.seconds, (int) c.drone, (int) c.ostinato, p ? 1 : 0, P.freq, P.q, P.gainDb, (int) P.ring, P.from, P.to, P.effectDb);
    std::printf ("%.2f,%.2f,%.1f,%.1f,%.2f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.2f,%d,%.3f,%.1f,%.2f,%.3f,%.1f,%.4f,%.2f,%.2f,%d\n", E.freq, E.prominenceDb, E.widthCents, E.q, E.jitterCents, E.contexts, E.overtones, E.family, (int) E.loose, E.hitShare, E.amongNotes, E.looseShare, E.levelSpread, E.baseShare, E.agreement, E.devSpread, E.notesHeard, E.presence, E.gridCents, E.tailDb, E.ringSeconds, E.seconds, E.confidence,
                 E.sections.empty() ? 0.0f : E.sections.front().from, E.sections.empty() ? 0.0f : E.sections.back().to, (int) E.sections.size());
}
int main (int argc, char** argv)
{
    const unsigned first = argc > 1 ? (unsigned) std::atoi (argv[1]) : 1; const int count = argc > 2 ? std::atoi (argv[2]) : 20; const double secs = argc > 3 ? std::atof (argv[3]) : 0;
    std::printf ("row,high,crowd,comb,pulse,seed,type,seconds,drone,ostinato,label,plantHz,plantQ,plantDb,plantRing,plantFrom,plantTo,effect,freq,prom,widthCents,q,jitter,contexts,overtones,family,loose,hitShare,amongNotes,looseShare,levelSpread,baseShare,agreement,devSpread,notesHeard,presence,grid,tail,ring,secondsSeen,conf,secFrom,secTo,nSections\n");
    for (unsigned seed = first; seed < first + (unsigned) count; ++seed)
        for (int type = 0; type < 4; ++type)
        {
            const double seconds = secs > 0 ? secs : (type == 2 ? (seed % 3 == 0 ? 64.0 : 32.0) : (seed % 4 == 0 ? 48.0 : 24.0));
            auto c = material::make (seed, type, seconds); Analyzer an; an.prepare (48000.0, 200.0); an.setPosition (0);
            for (size_t i = 0; i < c.x.size(); i += 512) an.push (c.x.data() + i, (int) std::min<size_t> (512, c.x.size() - i));
            Settings st; st.maxExhibits = 64; st.expectHits = type == 3; if (type == 1) st.maxHz = 3000;
            auto ex = an.verdict (st); std::vector<int> used (c.plants.size(), 0);
            for (auto& e : ex)
            {
                int m = -1; for (size_t k = 0; k < c.plants.size(); ++k) if (std::abs (1200.0 * std::log2 (e.freq / c.plants[k].freq)) < 70.0) m = (int) k;
                if (m >= 0) used[(size_t) m] = 1;
                line ("find", seed, c, m >= 0 ? &c.plants[(size_t) m] : nullptr, &e);
            }
            for (size_t k = 0; k < c.plants.size(); ++k) if (! used[k]) line ("miss", seed, c, &c.plants[k], nullptr);
            if (c.plants.empty() && ex.empty()) line ("clean", seed, c, nullptr, nullptr);
        }
    return 0;
}
