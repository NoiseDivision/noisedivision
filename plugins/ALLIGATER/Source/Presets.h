#pragma once
// ALLIGATER's factory presets: the controls they set (the rest at their defaults) and the curves they draw.
// Curves not drawn by a preset are the lane's neutral start. Patterns B to D are copies of A unless a preset draws them.
#include "Curve.h"
#include <algorithm>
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
        p.push_back ({ "OFFBEAT STABS", "GATES", "Short stabs on the off-beat eighths.", { { "sm_0_0", 10 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 0, 2 }, 0.5, 0.45, 0.6f, 8); } });
        p.push_back ({ "SLOW PULSE", "GATES", "Round quarter-note swells for pads.", { { "sm_0_0", 34 }, { "gateDepth", 80 } },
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
        // ================================ the second batch: styles and everyday jobs
        // (built from what rhythm shapers are used for most: sidechain pumps and low-end ducking, trance gates, wobbles,
        //  tremolo and auto-pan, chopped pads, half-speed bars, tape stops and stutters, stereo chops)
        auto part = [] (Shape& s, int kind, double period, float lo, float hi, double t0, double t1)   // a wave between two times
        { Shape w = wave (kind, period, lo, hi, t1 - t0); for (auto q : w.pts) { q.t += t0; s.pts.push_back (q); } };
        auto rolls = [] (Shape& s, double t, double len, int n, float top)                               // n quick hits from t, filling len
        {
            s.pts.erase (std::remove_if (s.pts.begin(), s.pts.end(), [t, len] (const Point& q) { return q.t >= t && q.t < t + len; }), s.pts.end());
            for (int k = 0; k < n; ++k) { const double a = t + k * len / n; s.pts.push_back ({ a, 0, 0, Curve }); s.pts.push_back ({ a + 1 / kTicks, top, -0.4f, Curve });
                                          s.pts.push_back ({ a + len / n * 0.7, top * 0.1f, 0, Curve }); s.pts.push_back ({ a + len / n * 0.7 + 2 / kTicks, 0, 0, Curve }); }
        };
        // ---- HOUSE
        p.push_back ({ "OFFBEAT HOUSE", "HOUSE", "A soft pump on every beat, and the highs opening on the off-beats.",
            { { "on_0_0", 0 }, { "on_0_1", 1 }, { "duckDepth", -9 }, { "sm_0_1", 15 }, { "on_3_0", 1 }, { "gateDepth", 60 }, { "sm_3_0", 12 } },
            [] (Curves& c) { c[slotOf (0, All, Duck)] = pump (1, 0.5, 0.4f, 8); c[slotOf (0, High, Gate)] = gates ({ 0, 2 }, 0.5, 0.8, 0.3f, 8); } });
        p.push_back ({ "SHUFFLE CHOPS", "HOUSE", "Swung 1/16 chops with a little rounding, for chords and vocal loops.", { { "swing", 55 }, { "sm_0_0", 8 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 0, 1, 1, 0, 1, 1, 0 }, 0.25, 0.75, 0.2f, 8); } });
        // ---- TECHNO
        p.push_back ({ "THREE OVER FOUR", "TECHNO", "Dotted-eighth chops in a 3-beat loop against the 4/4, under a slow 4-bar filter rise.",
            { { "on_0_2", 1 }, { "filterLo", 400 }, { "filterRes", 30 }, { "sm_0_2", 20 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1, 1, 1 }, 0.75, 0.6, 0.4f, 3); c[slotOf (0, All, Filter)] = wave (2, 16, 0.15f, 0.95f, 16); } });
        p.push_back ({ "ROLLING LOWS", "TECHNO", "The lows pump hard on each beat while the mids step through a filter in sixteenths.",
            { { "on_0_0", 0 }, { "on_1_1", 1 }, { "duckDepth", -30 }, { "on_2_2", 1 }, { "filterLo", 300 }, { "filterHi", 6000 }, { "filterRes", 40 }, { "sm_2_2", 25 } },
            [] (Curves& c) { c[slotOf (0, Low, Duck)] = pump (1, 0.7, 0.5f, 8); c[slotOf (0, Mid, Filter)] = randomSteps (0.25, 0.1f, 0.9f, 23, 8); } });
        // ---- TRANCE
        p.push_back ({ "UPLIFT GATE", "TRANCE", "A 1/16 gate that chains two rhythms, with a double-time fill at the end of every four bars.",
            { { "chainOn", 1 }, { "chainBars", 1 }, { "chain1", 0 }, { "chain2", 0 }, { "chain3", 1 }, { "chain4", 0 }, { "varEvery", 2 }, { "varMode", 0 }, { "sm_0_0", 6 } },
            [anthem] (Curves& c) { c[slotOf (0, All, Gate)] = gates (anthem, 0.25, 0.8, 0.35f, 8); c[slotOf (1, All, Gate)] = gates ({ 2, 1, 0, 1, 1, 0, 1, 1 }, 0.25, 0.8, 0.35f, 8); } });
        // ---- BASS MUSIC
        p.push_back ({ "HALF-TIME WOBBLE", "BASS MUSIC", "A resonant low-pass wobble that speeds up through two bars: quarters, eighths, triplets, sixteenths.",
            { { "on_0_0", 0 }, { "on_0_2", 1 }, { "filterLo", 120 }, { "filterHi", 4500 }, { "filterRes", 50 }, { "sm_0_2", 10 } },
            [part] (Curves& c)
            {
                Shape s; s.len = 8; s.pts.clear();
                part (s, 0, 1, 0.05f, 0.9f, 0, 2); part (s, 0, 0.5, 0.05f, 0.9f, 2, 4); part (s, 0, 1.0 / 3, 0.05f, 0.9f, 4, 6); part (s, 0, 0.25, 0.05f, 0.9f, 6, 8);
                tidy (s); c[slotOf (0, All, Filter)] = s;
            } });
        p.push_back ({ "CHORD SWELLS", "BASS MUSIC", "Each beat swells up from silence, like a reversed sidechain: big chords that breathe.", { { "sm_0_0", 30 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = wave (2, 1, 0, 1, 8); } });
        // ---- TRAP / HIP-HOP
        p.push_back ({ "HAT ROLLS", "HIP-HOP", "The highs chop in sixteenths with triplet rolls; the lows are left alone.",
            { { "on_0_0", 0 }, { "on_3_0", 1 }, { "highX", 5000 } },
            [rolls] (Curves& c)
            {
                Shape h = gates ({ 2, 1, 1, 1 }, 0.25, 0.6, 0.4f, 8);
                rolls (h, 3.5, 0.5, 6, 0.75f); rolls (h, 7.0, 0.5, 4, 0.75f); rolls (h, 7.5, 0.5, 8, 0.7f);
                tidy (h); c[slotOf (0, High, Gate)] = h;
            } });
        p.push_back ({ "HALF-SPEED BAR", "HIP-HOP", "Every fourth bar plays at half speed, then snaps back on the downbeat.", { { "on_0_0", 0 }, { "on_0_3", 1 } },
            [] (Curves& c) { Shape s = flat (0.5f, 16); s.pts = { { 0, 0.5f, 0, Hold }, { 12, 0.21f, 0, Hold } }; tidy (s); c[slotOf (0, All, Time)] = s; } });
        p.push_back ({ "DUSTY SWING", "HIP-HOP", "Lazy swung eighths, gently crushed and a little narrow, for loops and keys.",
            { { "swing", 60 }, { "gateDepth", 55 }, { "sm_0_0", 30 }, { "on_0_5", 1 }, { "crushBits", 10 }, { "crushRate", 16000 }, { "crushDrive", 20 }, { "mixCrush", 60 },
              { "on_0_4", 1 }, { "widthAmt", 40 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1 }, 0.5, 0.7, 0.3f, 8); c[slotOf (0, All, Crush)] = flat (0.5f, 8); c[slotOf (0, All, Width)] = flat (0.3f, 8); } });
        // ---- BREAKS
        p.push_back ({ "BREAK CHOPPER", "BREAKS", "A broken 1/16 chop pattern, with a 1/32 stutter at the end of every two bars.", { { "on_0_3", 1 } },
            [] (Curves& c)
            {
                c[slotOf (0, All, Gate)] = gates ({ 2, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1 }, 0.25, 0.85, 0.25f, 8);
                Shape s = flat (0.5f, 8); s.pts = { { 0, 0.5f, 0, Hold }, { 7.5, 0.88f, 0, Hold } }; tidy (s); c[slotOf (0, All, Time)] = s;
            } });
        // ---- PADS AND AMBIENT
        p.push_back ({ "SLOW TIDE", "AMBIENT", "Three slow waves of different lengths: a soft pulse, a filter breath and the width, never lining up the same way.",
            { { "gateDepth", 40 }, { "sm_0_0", 60 }, { "on_0_2", 1 }, { "filterLo", 900 }, { "filterHi", 14000 }, { "sm_0_2", 40 }, { "on_0_4", 1 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = wave (0, 2, 0, 1, 2); c[slotOf (0, All, Filter)] = wave (0, 14, 0.2f, 1, 14); c[slotOf (0, All, Width)] = wave (0, 6, 0.25f, 0.9f, 6); } });
        p.push_back ({ "TREMOLO PAN", "AMBIENT", "A classic eighth-note tremolo, panning slowly left and right over a bar.",
            { { "gateDepth", 45 }, { "on_0_4", 1 }, { "widthMode", 1 }, { "panAmt", 60 }, { "sm_0_4", 30 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = wave (0, 0.5, 0, 1, 8); c[slotOf (0, All, Width)] = wave (1, 4, 0.1f, 0.9f, 8); } });
        p.push_back ({ "PAD SEQUENCER", "AMBIENT", "Turns a held pad into a sixteenth-note sequence, with filter steps for accents.",
            { { "sm_0_0", 12 }, { "on_0_2", 1 }, { "filterLo", 600 }, { "filterRes", 25 }, { "sm_0_2", 15 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1, 0, 1, 1, 0, 1, 1, 2, 0, 1, 1, 0, 1, 1, 0 }, 0.25, 0.65, 0.2f, 4); c[slotOf (0, All, Filter)] = randomSteps (0.25, 0.3f, 1.0f, 41, 4); } });
        // ---- MIXING: the everyday jobs
        p.push_back ({ "KICK CLEARS THE LOWS", "MIXING", "Only the lows duck when the kick on the sidechain hits; the rest of the sound stays put. For basslines under a kick.",
            { { "on_0_0", 0 }, { "on_1_1", 1 }, { "duckTrig", 1 }, { "duckDepth", -18 }, { "lowX", 150 } },
            [] (Curves& c) { c[slotOf (0, Low, Duck)] = pump (1, 0.35, 0.5f, 1); } });
        p.push_back ({ "VOCAL GROOVE", "MIXING", "A gentle 4 dB dip on every beat: vocals and pads that move with the groove without sounding pumped.",
            { { "on_0_0", 0 }, { "on_0_1", 1 }, { "duckDepth", -4 }, { "sm_0_1", 25 } },
            [] (Curves& c) { c[slotOf (0, All, Duck)] = pump (1, 0.5, 0.3f, 8); } });
        p.push_back ({ "STEREO CHOPS", "MIXING", "Sixteenth chops that alternate left and right, for percussion and backing vocals.",
            { { "on_0_4", 1 }, { "widthMode", 1 }, { "panAmt", 80 } },
            [] (Curves& c) { c[slotOf (0, All, Gate)] = gates ({ 2, 1, 1, 1 }, 0.25, 0.7, 0.3f, 8); c[slotOf (0, All, Width)] = wave (4, 0.5, 0.15f, 0.85f, 8); } });
        // ---- PERFORM: MIDI in and out
        p.push_back ({ "MIDI SCENES", "PERFORM", "Plays from MIDI: C1 to D#1 pick four gate rhythms, and each note restarts it. Sequence the scenes in a MIDI clip.",
            { { "trigger", 1 } },
            [anthem] (Curves& c)
            {
                c[slotOf (0, All, Gate)] = gates ({ 2 }, 0.25, 0.7, 0.3f, 4);
                c[slotOf (1, All, Gate)] = gates (anthem, 0.25, 0.8, 0.35f, 4);
                c[slotOf (2, All, Gate)] = gates ({ 2, 1, 1 }, 1.0 / 3, 0.65, 0.4f, 4);
                c[slotOf (3, All, Gate)] = gates ({ 2, 0, 0, 1, 0, 0, 1, 0 }, 0.25, 0.85, 0.3f, 4);
            } });
        p.push_back ({ "PUMP TO CC", "PERFORM", "A beat pump that also goes out as MIDI CC 74: map it in a synth to move its filter with the pump.",
            { { "on_0_0", 0 }, { "on_0_1", 1 }, { "duckDepth", -12 }, { "midiLane", 2 }, { "midiCC", 74 } },
            [] (Curves& c) { c[slotOf (0, All, Duck)] = pump (1, 0.55, 0.45f, 8); } });
        for (auto& x : p) { auto d = x.draw; x.draw = [d] (Curves& c) { d (c); toAll (c); }; }
        return p;
    }();
    return list;
}
} // namespace ag
