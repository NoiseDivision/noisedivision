#pragma once
// VITALS: the tonal balance curve, made the way TRANSPLANT makes it: the spectrum smoothed over about 1/3 octave
// (a Gaussian in log frequency), levelled on the tilted 100 Hz - 5 kHz mean, and drawn as it is (falling with
// frequency), against the EDM range untilted the same way.
#include "Engine.h"

namespace vt
{
struct TonalCurve
{
    static constexpr double f0 = 30.0, f1 = 20000.0;
    static double freqAt (int i, int n) { return f0 * std::pow (f1 / f0, (double) i / (n - 1)); }
    // rowsDb: a per-row spectrum (Engine::kRows values, dB). out: n points from 30 Hz to 20 kHz, levelled, untilted.
    template <typename Get>
    static bool make (Get rowsDb, int n, std::vector<float>& out)
    {
        static thread_local std::vector<double> pw; pw.resize (Engine::kRows);
        double total = 0;
        for (int r = 0; r < Engine::kRows; ++r) { pw[(size_t) r] = std::pow (10.0, rowsDb (r) / 10.0); total += pw[(size_t) r]; }
        out.assign ((size_t) n, 0.0f);
        if (total < 1e-12) return false;
        const double perOct = Engine::hzRow (2000.0) - Engine::hzRow (1000.0), sg = perOct / 6.0;
        double m = 0; int mn = 0;
        for (int i = 0; i < n; ++i)
        {
            const double f = freqAt (i, n), c = Engine::hzRow (f);
            double acc = 0, w = 0;
            for (int k = std::max (0, (int) (c - 3 * sg)); k <= std::min (Engine::kRows - 1, (int) (c + 3 * sg)); ++k)
            {
                const double ww = std::exp (-0.5 * ((k - c) / sg) * ((k - c) / sg)); acc += ww * pw[(size_t) k]; w += ww;
            }
            out[(size_t) i] = (float) (10.0 * std::log10 (acc / std::max (1e-12, w) + 1e-14));
            if (f >= 100 && f <= 5000) { m += out[(size_t) i] - edm::untilt (f); ++mn; }
        }
        for (auto& o : out) o -= (float) (m / std::max (1, mn));
        return true;
    }
    // the range, untilted: (lo, hi) at f
    static float lo (double f) { return (float) (edm::at (edm::lo, f) + edm::untilt (f)); }
    static float hi (double f) { return (float) (edm::at (edm::hi, f) + edm::untilt (f)); }
};
}
