#pragma once
// KIT MAP: the parts of each drum that get their own level.
// Each part is a bell (a band-pass added to / taken from the signal) that only acts while its drum is hitting.
// Frequencies come from a SCAN (or are dragged by hand); levels are parameters (automatable, macro targets).
//
// Drums (also the engine's activity index and the scan's hit kind):
//   0 KICK  1 SNARE (an accent)  2 HATS  3 RIM (rimshot or cross-stick)  4 GHOST (a quiet snare)  5 TOMS
#include <cmath>
namespace kit
{
enum Drum { dKick = 0, dSnare, dHats, dRim, dGhost, dToms, kNumDrums };

struct Part
{
    const char* id;       // parameter id is "pg_" + id; frequency lives in the KITMAP state as "f_" + id
    const char* label;    // shown in the block
    const char* full;     // name for the host / macros
    int mode;             // 0 BUS, 1 KICK, 2 SNARE, 3 HATS, 4 TOMS
    int drum;             // Drum
    float defHz, lo, hi;  // where the scan looks for it, and how far it can be dragged
    float q;
};

constexpr int kNumParts = 27, kMaxPartsPerMode = 12;
inline const Part* parts()
{
    static const Part p[kNumParts] = {
        { "bus_kbody",   "BODY",   "Bus Kick Body",     0, dKick,    55,   35,   120, 1.2f },
        { "bus_kbox",    "BOX",    "Bus Kick Box",      0, dKick,   320,  200,   600, 1.4f },
        { "bus_kclick",  "CLICK",  "Bus Kick Click",    0, dKick,  3200, 1500,  6000, 0.9f },
        { "bus_sbody",   "BODY",   "Bus Snare Body",    0, dSnare,  200,  120,   350, 1.3f },
        { "bus_sring",   "RING",   "Bus Snare Ring",    0, dSnare,  900,  400,  1500, 2.2f },
        { "bus_scrack",  "CRACK",  "Bus Snare Crack",   0, dSnare, 5000, 2500,  9000, 0.8f },
        { "bus_rknock",  "KNOCK",  "Bus Rim Knock",     0, dRim,    650,  350,  1200, 1.5f },
        { "bus_rring",   "RING",   "Bus Rim Ring",      0, dRim,   1700, 1000,  3500, 2.0f },
        { "bus_gbody",   "BODY",   "Bus Ghost Body",    0, dGhost,  200,  120,   350, 1.3f },
        { "bus_gwires",  "WIRES",  "Bus Ghost Wires",   0, dGhost, 5000, 2500,  9000, 0.8f },
        { "bus_hair",    "AIR",    "Bus Hats Air",      0, dHats, 10000, 6000, 16000, 0.7f },
        { "kick_body",   "BODY",   "Kick Body",         1, dKick,    55,   35,   120, 1.2f },
        { "kick_box",    "BOX",    "Kick Box",          1, dKick,   320,  200,   600, 1.4f },
        { "kick_click",  "CLICK",  "Kick Click",        1, dKick,  3400, 1500,  6000, 0.9f },
        { "snare_body",  "BODY",   "Snare Body",        2, dSnare,  200,  120,   350, 1.3f },
        { "snare_ring",  "RING",   "Snare Ring",        2, dSnare,  900,  400,  1500, 2.2f },
        { "snare_crack", "CRACK",  "Snare Crack",       2, dSnare, 5000, 2500,  9000, 0.8f },
        { "snare_rknock","KNOCK",  "Snare Rim Knock",   2, dRim,    650,  350,  1200, 1.5f },
        { "snare_rring", "RING",   "Snare Rim Ring",    2, dRim,   1700, 1000,  3500, 2.0f },
        { "snare_gbody", "BODY",   "Snare Ghost Body",  2, dGhost,  200,  120,   350, 1.3f },
        { "snare_gwires","WIRES",  "Snare Ghost Wires", 2, dGhost, 5000, 2500,  9000, 0.8f },
        { "hats_bleed",  "BLEED",  "Hats Bleed",        3, dHats,   250,   80,   700, 0.8f },
        { "hats_clang",  "CLANG",  "Hats Clang",        3, dHats,  3000, 1200,  6000, 1.0f },
        { "hats_sizzle", "SIZZLE", "Hats Sizzle",       3, dHats, 10000, 6000, 16000, 0.7f },
        { "toms_body",   "BODY",   "Toms Body",         4, dToms,   110,   60,   260, 1.2f },
        { "toms_box",    "BOX",    "Toms Box",          4, dToms,   420,  260,   800, 1.4f },
        { "toms_stick",  "STICK",  "Toms Stick",        4, dToms,  3500, 1500,  7000, 1.0f },
    };
    return p;
}
inline int clampMode (int m) { return m < 0 ? 0 : m > 4 ? 4 : m; }
inline int firstOf (int mode) { static const int f[] = { 0, 11, 14, 21, 24 }; return f[clampMode (mode)]; }
inline int countOf (int mode) { static const int c[] = { 11, 3, 7, 3, 3 }; return c[clampMode (mode)]; }

// the rows (lanes) of each mode, top to bottom
inline int numRows (int mode) { static const int n[] = { 5, 1, 3, 1, 1 }; return n[clampMode (mode)]; }
inline int rowDrum (int mode, int row)
{
    static const int bus[] = { dKick, dSnare, dRim, dGhost, dHats }, snare[] = { dSnare, dRim, dGhost };
    switch (clampMode (mode))
    {
        case 0: return bus[row < 0 ? 0 : row > 4 ? 4 : row];
        case 1: return dKick;
        case 2: return snare[row < 0 ? 0 : row > 2 ? 2 : row];
        case 3: return dHats;
        default: return dToms;
    }
}
inline int rowOfDrum (int mode, int drum)
{
    for (int r = 0; r < numRows (mode); ++r) if (rowDrum (mode, r) == drum) return r;
    return 0;
}
inline const char* drumName (int drum) { static const char* n[] = { "KICK", "SNARE", "HATS", "RIM", "GHOST", "TOMS" }; return n[drum < 0 ? 0 : drum > 5 ? 5 : drum]; }
// which drum a scan hit counts for in a mode (-1: not in this mode)
inline bool modeHasDrum (int mode, int drum) { for (int r = 0; r < numRows (mode); ++r) if (rowDrum (mode, r) == drum) return true; return false; }
// which hit wins when two drums trip at once: kick, then the snare family, then hats
inline int priority (int drum) { static const int p[] = { 0, 1, 2, 1, 1, 0 }; return p[drum < 0 ? 0 : drum > 5 ? 5 : drum]; }

constexpr int kSpecPoints = 160;          // 20 Hz .. 20 kHz, log spaced
inline float specHz (int i) { return 20.f * std::pow (1000.f, (float) i / (float) (kSpecPoints - 1)); }
} // namespace kit
