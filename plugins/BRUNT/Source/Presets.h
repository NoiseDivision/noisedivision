#pragma once
#include "BruntDSP.h"
#include <vector>

namespace tw
{
// A preset is the lines, PUNCH, AIR, which hits it works on and where the two lines meet.
// mode: 0 = one line for the whole sound (in `full`), 1 = two lines (low and high).
struct Preset { const char* cat; const char* name; std::vector<Point> high, low; float punch, air; int hits; float split; int mode; std::vector<Point> full; };
inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> p = {
        { "START", "DEFAULT, NOTHING SHAPED", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 0 }, { 300, 0 } } },
        { "ONE LINE", "MORE ATTACK", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 6 }, { 8, 6 }, { 28, 0 }, { 300, 0 } } },
        { "ONE LINE", "A LOT MORE ATTACK", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 10 }, { 6, 10 }, { 24, 0 }, { 300, 0 } } },
        { "ONE LINE", "SOFTER ATTACK", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, -6 }, { 10, -6 }, { 35, 0 }, { 300, 0 } } },
        { "ONE LINE", "PUSHED FURTHER BACK", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, -10 }, { 14, -10 }, { 50, 0 }, { 300, 0 } } },
        { "ONE LINE", "LONGER BODY", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 0 }, { 30, 0 }, { 90, 4 }, { 220, 4 }, { 300, 0 } } },
        { "ONE LINE", "SHORTER AND TIGHTER", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 0 }, { 40, 0 }, { 120, -8 }, { 300, -8 } } },
        { "ONE LINE", "MORE ATTACK, LESS TAIL", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 6 }, { 8, 6 }, { 30, 0 }, { 60, 0 }, { 140, -7 }, { 300, -7 } } },
        { "ONE LINE", "ROUNDER: LESS ATTACK, MORE BODY", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, -5 }, { 10, -5 }, { 35, 0 }, { 90, 4 }, { 220, 4 }, { 300, 0 } } },
        { "ONE LINE", "MORE ROOM", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 0 }, { 60, 0 }, { 160, 6 }, { 300, 6 } } },
        { "ONE LINE", "CUT THE TAIL OFF", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 0, { { 0, 2 }, { 30, 2 }, { 90, -14 }, { 300, -14 } } },
        { "ONE LINE", "GHOST NOTES UP, MAIN HITS LEFT ALONE", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsQuiet, 180, 0, { { 0, 5 }, { 40, 5 }, { 150, 2 }, { 300, 0 } } },
        { "ONE LINE", "LOUD HITS ONLY, MORE SNAP", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 0, hitsLoud, 180, 0, { { 0, 7 }, { 8, 7 }, { 26, 0 }, { 300, 0 } } },
        { "ONE LINE", "BRIGHTER HITS (ATTACK AND AIR)", { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 30, hitsAll, 180, 0, { { 0, 4 }, { 8, 4 }, { 28, 0 }, { 300, 0 } } },
        { "KICK", "KICK, MORE CLICK, LONGER BODY", { { 0, 7 }, { 9, 7 }, { 25, 0 }, { 300, 0 } }, { { 0, -3 }, { 30, -3 }, { 80, 5 }, { 220, 5 }, { 300, 0 } }, 38, 20, hitsAll, 180, 1, { { 0, 0 }, { 300, 0 } } },
        { "KICK", "KICK, SHORT AND TIGHT", { { 0, 4 }, { 8, 4 }, { 24, 0 }, { 300, 0 } }, { { 0, 2 }, { 40, 2 }, { 110, -9 }, { 300, -9 } }, 20, 0, hitsAll, 150, 1, { { 0, 0 }, { 300, 0 } } },
        { "KICK", "KICK, ALL THUMP", { { 0, -4 }, { 12, -4 }, { 40, 0 }, { 300, 0 } }, { { 0, 3 }, { 60, 5 }, { 200, 3 }, { 300, 0 } }, 60, 0, hitsAll, 180, 1, { { 0, 0 }, { 300, 0 } } },
        { "SNARE", "SNARE, MORE CRACK", { { 0, 8 }, { 6, 8 }, { 22, 0 }, { 300, 0 } }, { { 0, 3 }, { 20, 3 }, { 60, 0 }, { 300, 0 } }, 15, 30, hitsAll, 250, 1, { { 0, 0 }, { 300, 0 } } },
        { "SNARE", "SNARE, LESS RING", { { 0, 2 }, { 15, 2 }, { 70, -8 }, { 300, -8 } }, { { 0, 0 }, { 40, 0 }, { 120, -6 }, { 300, -6 } }, 0, 10, hitsAll, 250, 1, { { 0, 0 }, { 300, 0 } } },
        { "SNARE", "GHOST NOTES UP", { { 0, 6 }, { 30, 6 }, { 120, 2 }, { 300, 0 } }, { { 0, 3 }, { 60, 3 }, { 300, 0 } }, 0, 25, hitsQuiet, 250, 1, { { 0, 0 }, { 300, 0 } } },
        { "LOOPS", "DRUM LOOP, PUNCHIER", { { 0, 5 }, { 8, 5 }, { 28, 0 }, { 300, 0 } }, { { 0, 3 }, { 25, 3 }, { 70, 0 }, { 300, 0 } }, 30, 20, hitsAll, 180, 1, { { 0, 0 }, { 300, 0 } } },
        { "LOOPS", "DRUM LOOP, LESS ROOM", { { 0, 1 }, { 20, 1 }, { 90, -7 }, { 300, -7 } }, { { 0, 1 }, { 40, 1 }, { 130, -5 }, { 300, -5 } }, 10, 0, hitsAll, 180, 1, { { 0, 0 }, { 300, 0 } } },
        { "LOOPS", "DRUM LOOP, SOFTER, FURTHER BACK", { { 0, -7 }, { 10, -7 }, { 35, 0 }, { 300, 0 } }, { { 0, -3 }, { 25, -3 }, { 70, 0 }, { 300, 0 } }, 0, 0, hitsAll, 180, 1, { { 0, 0 }, { 300, 0 } } },
        { "OTHER", "BASS, TIGHTER NOTES", { { 0, 3 }, { 12, 3 }, { 40, 0 }, { 300, 0 } }, { { 0, 0 }, { 60, 0 }, { 180, -5 }, { 300, -5 } }, 25, 0, hitsAll, 120, 1, { { 0, 0 }, { 300, 0 } } },
        { "OTHER", "ACOUSTIC GUITAR, LESS PICK", { { 0, -6 }, { 8, -6 }, { 30, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 0 } }, 0, 15, hitsAll, 200, 1, { { 0, 0 }, { 300, 0 } } },
        { "OTHER", "PLUCK, SNAPPIER", { { 0, 6 }, { 7, 6 }, { 22, 0 }, { 300, 0 } }, { { 0, 2 }, { 20, 2 }, { 50, 0 }, { 300, 0 } }, 0, 20, hitsAll, 200, 1, { { 0, 0 }, { 300, 0 } } },
    };
    return p;
}
// SHAPE: three starting points for the lines
struct Start { const char* name; std::vector<Point> high, low; };
inline const Start& start (int i)
{
    static const Start s[3] = {
        { "SNAP",   { { 0, 6 }, { 8, 6 }, { 25, 0 }, { 300, 0 } },   { { 0, 3 }, { 15, 3 }, { 50, 0 }, { 300, 0 } } },
        { "SOFTEN", { { 0, -6 }, { 10, -6 }, { 30, 0 }, { 300, 0 } }, { { 0, -3 }, { 20, -3 }, { 60, 0 }, { 300, 0 } } },
        { "LONGER", { { 0, 0 }, { 30, 0 }, { 90, 3 }, { 220, 3 }, { 300, 0 } }, { { 0, 0 }, { 40, 0 }, { 90, 5 }, { 220, 5 }, { 300, 0 } } } };
    return s[std::clamp (i, 0, 2)];
}
}
