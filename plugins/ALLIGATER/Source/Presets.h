#pragma once
// ALLIGATER's factory presets: the controls they set (the rest at their defaults) and the curves they draw.
// Curves not drawn by a preset are the lane's neutral start. Patterns B to D are copies of A unless a preset draws them.
#include "Curve.h"
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace ag
{
using Curves = std::map<int, Shape>;     // slot -> curve
struct Preset { const char* name; const char* group; const char* info; std::vector<std::pair<const char*, float>> set; std::function<void (Curves&)> draw; };

inline void toAll (Curves& c)            // patterns B-D: copies of A where not drawn
{
    Curves add;
    for (auto& kv : c) { const int slot = kv.first; if (slot / (kBands * kLanes) != 0) continue; for (int p = 1; p < kPatterns; ++p) { const int s2 = slot + p * kBands * kLanes; if (! c.count (s2)) add[s2] = kv.second; } }
    for (auto& kv : add) c[kv.first] = kv.second;
}

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list = []
    {
        std::vector<Preset> p;
        const std::vector<int> anthem { 2,0,1,1, 0,1,0,1, 2,0,1,1, 0,1,1,0 };
        // ---- GATES
        p.push_back ({ "INIT", "GATES", "A plain 1/16 gate on everything. Draw your own from here.", {},
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2 }, 0.25, 0.7, 0.0f, 8); } });
        p.push_back ({ "ANTHEM CHOPS", "GATES", "The classic trance gate, accents on the beat, a soft echo in the gaps.", { { "ghost", 1 }, { "ghostLevel", -16 } },
            [anthem] (Curves& c) { c[slotOf (0, All, Gate)] = gates (anthem, 0.25, 0.82, 0.5f, 8); c[slotOf (1, All, Gate)] = gates ({ 2,0,1,0, 1,0,1,1 }, 0.25, 0.82, 0.5f, 8); } });
        p.push_back ({ "OFFBEAT STABS", "GATES", "Short stabs on the off-beat eighths.", { { "gateSmooth", 1.5f } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 0, 2 }, 0.5, 0.45, 0.6f, 8); } });
        p.push_back ({ "SLOW PULSE", "GATES", "Round quarter-note swells for pads.", { { "gateSmooth", 18 }, { "gateDepth", 80 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = wave (0, 1, 0, 1, 8); } });
        p.push_back ({ "TRIPLET RUN", "GATES", "Eighth-note triplets that lean forward.", {},
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1, 1 }, 1.0 / 3, 0.65, 0.4f, 8); } });
        p.push_back ({ "FOLLOWED CHOPS", "GATES", "1/16 chops that snap to the sound's own notes (FOLLOW THE NOTES).", { { "follow", 1 }, { "followReach", 35 } },
            [anthem] (Curves& c) { c[slotOf (0, All, Gate)] = gates (anthem, 0.25, 0.8, 0.4f, 8); } });
        // ---- PUMPS
        p.push_back ({ "PUMP 1/4", "PUMPS", "Sidechain-style pumping on every beat, locked to the song.", { { "on_0_0", 0 }, { "on_0_1", 1 } },
            [] (Curves& c) { c[slotOf (0, All, Duck)] = pump (1, 0.55, 0.45f, 8); } });
        p.push_back ({ "PUMP FROM KICK", "PUMPS", "The same pump, restarted by the kick on the sidechain.", { { "on_0_0", 0 }, { "on_0_1", 1 }, { "duckTrig", 1 } },
            [] (Curves& c) { c[slotOf (0, All, Duck)] = pump (1, 0.6, 0.5f, 1); } });
        p.push_back ({ "PUMP + CHOPS", "PUMPS", "A beat pump under a 1/16 gate.", { { "on_0_1", 1 }, { "duckDepth", -12 } },
            [anthem] (Curves& c) { c[slotOf (0, All, Gate)] = gates (anthem, 0.25, 0.8, 0.3f, 8); c[slotOf (0, All, Duck)] = pump (1, 0.6, 0.4f, 8); } });
        // ---- FILTER
        p.push_back ({ "FILTER WALK", "FILTER", "Random eighth-note filter steps under a gate.", { { "on_0_2", 1 }, { "filterRes", 35 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 1 }, 0.25, 0.75, 0.3f, 8); c[slotOf (0, All, Filter)] = randomSteps (0.5, 0.25f, 0.95f, 7, 8); } });
        p.push_back ({ "OPEN UP", "FILTER", "A low-pass opening over four bars.", { { "on_0_0", 0 }, { "on_0_2", 1 }, { "filterRes", 25 } },
            [] (Curves& c) { c[slotOf (0, All, Filter)] = wave (2, 16, 0.05f, 1, 16); } });
        // ---- TIME
        p.push_back ({ "STUTTER END", "TIME", "The last beat of every two bars stutters in 1/16 and 1/32.", { { "on_0_0", 0 }, { "on_0_3", 1 } },
            [] (Curves& c) { Shape s = flat (0.5f, 8); s.pts = { { 0, 0.5f, 0, Hold }, { 7, 0.8f, 0, Hold }, { 7.5, 0.88f, 0, Hold } }; tidy (s); c[slotOf (0, All, Time)] = s; } });
        p.push_back ({ "TAPE STOP", "TIME", "The last bar of four slows to a stop.", { { "on_0_0", 0 }, { "on_0_3", 1 } },
            [] (Curves& c) { Shape s = flat (0.5f, 16); s.pts = { { 0, 0.5f, 0, Hold }, { 12, 0.41f, 0.3f, Curve }, { 15.75, 0, 0, Hold } }; tidy (s); c[slotOf (0, All, Time)] = s; } });
        // ---- STEREO
        p.push_back ({ "WIDE SWING", "STEREO", "Swung 1/16 chops that breathe wide and narrow every bar.", { { "on_0_4", 1 }, { "swing", 30 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1, 1, 1 }, 0.25, 0.7, 0.4f, 8); c[slotOf (0, All, Width)] = wave (0, 4, 0.2f, 0.95f, 8); } });
        p.push_back ({ "PING PAN", "STEREO", "Eighths bouncing left and right.", { { "on_0_4", 1 }, { "widthMode", 1 }, { "panAmt", 70 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 1 }, 0.5, 0.6, 0.4f, 8); c[slotOf (0, All, Width)] = wave (4, 1, 0.1f, 0.9f, 8); } });
        // ---- LO-FI
        p.push_back ({ "GRIT ACCENTS", "LO-FI", "Bit-crush only on the accents of a 1/16 gate.", { { "on_0_5", 1 }, { "crushBits", 5 } },
            [anthem] (Curves& c) { c[slotOf (0, All, Gate)] = gates (anthem, 0.25, 0.8, 0.4f, 8); c[slotOf (0, All, Crush)] = gates ({ 1, 0, 0, 0 }, 0.25, 0.9, 0.0f, 8); } });
        // ---- BANDS
        p.push_back ({ "SPLIT RHYTHM", "BANDS", "One sound, three rhythms: lows on quarters, mids on off-beats, highs on sixteenths with rolls.",
            { { "on_0_0", 0 }, { "on_1_0", 1 }, { "on_2_0", 1 }, { "on_3_0", 1 } },
            [] (Curves& c)
            {
                c[slotOf (0, Low, Gate)] = gates ({ 1 }, 1, 0.8, 0.5f, 8);
                c[slotOf (0, Mid, Gate)] = gates ({ 0, 1 }, 0.5, 0.7, 0.5f, 8);
                Shape h = gates ({ 1 }, 0.25, 0.6, 0.4f, 8);
                for (double t : { 3.75, 7.25, 7.5, 7.75 }) { h.pts.erase (std::remove_if (h.pts.begin(), h.pts.end(), [t] (const Point& q) { return q.t >= t && q.t < t + 0.25; }), h.pts.end()); for (int k = 0; k < 3; ++k) { const double a = t + k / 12.0; h.pts.push_back ({ a, 0, 0, Curve }); h.pts.push_back ({ a + 1 / kTicks, 0.7f, -0.4f, Curve }); h.pts.push_back ({ a + 0.06, 0.08f, 0, Curve }); h.pts.push_back ({ a + 0.07, 0, 0, Curve }); } }
                tidy (h); c[slotOf (0, High, Gate)] = h;
            } });
        for (auto& x : p) { auto d = x.draw; x.draw = [d] (Curves& c) { d (c); toAll (c); }; }
        return p;
    }();
    return list;
}
} // namespace ag
