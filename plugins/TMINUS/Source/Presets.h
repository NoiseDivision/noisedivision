// T-MINUS's missions (presets), in sections by the size of the build. Names say how they sound.
#pragma once
namespace tminus
{
struct Preset { const char* section; const char* name; float filter; int roll; float pitch, space, width, grit, rise, airTone; };
// filter, space, width, grit, rise, airTone: 0..100 %; roll: the fastest repeat (0 off, 1 1/4, 2 1/8, 3 1/16, 4 1/32); pitch: semitones at the top
inline const Preset kPresets[] = {
    { "",                 "INIT",                 100, 4,  7, 60, 60, 30, 55, 60 },
    { "SOUNDING ROCKETS", "LIGHT LIFT",            55, 2,  2, 35, 30,  0, 35, 70 },
    { "SOUNDING ROCKETS", "FILTER CLIMB",         100, 0,  0, 25, 20,  0, 20, 80 },
    { "SOUNDING ROCKETS", "VOCAL LIFT",            70, 0,  3, 55, 40, 10, 30, 50 },
    { "SOUNDING ROCKETS", "TOP LOOP TENSION",      80, 3,  0, 30, 50, 20, 25, 90 },
    { "ORBITAL",          "CLUB CLIMB",            85, 3,  5, 55, 50, 25, 50, 60 },
    { "ORBITAL",          "HOUSE BUILD",           90, 3,  4, 60, 55, 20, 45, 70 },
    { "ORBITAL",          "SNARE ROLL RISE",       70, 4,  3, 45, 40, 30, 45, 50 },
    { "ORBITAL",          "WIDE OPEN",             75, 2,  4, 75, 90, 15, 50, 65 },
    { "HEAVY LIFT",       "FESTIVAL CLIMB",       100, 4,  7, 75, 70, 40, 65, 55 },
    { "HEAVY LIFT",       "BIG ROOM",             100, 4,  9, 80, 75, 55, 70, 45 },
    { "HEAVY LIFT",       "TRANCE ASCENT",         90, 3,  7, 90, 80, 25, 75, 35 },
    { "HEAVY LIFT",       "BASS HOUSE PRESSURE",  100, 4,  5, 60, 60, 70, 60, 60 },
    { "SUPER HEAVY",      "FULL THRUST",          100, 4, 12, 100, 100, 80, 90, 50 },
    { "SUPER HEAVY",      "MAXIMUM PRESSURE",     100, 4, 10, 85, 90, 100, 85, 60 },
    { "SUPER HEAVY",      "HARD RAMP",            100, 4, 12, 70, 80, 90, 80, 40 },
    { "SUPER HEAVY",      "DEEP SPACE LAUNCH",     90, 3, 12, 100, 100, 50, 100, 30 },
};
constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
inline const char* kSections[] = { "SOUNDING ROCKETS", "ORBITAL", "HEAVY LIFT", "SUPER HEAVY" };
inline const char* sectionNote (int i)
{
    static const char* n[] = { "small: a lift for a loop, a vocal or a short section", "medium: club builds, 8 to 16 bars", "large: festival builds and big drops", "extreme: everything at full thrust" };
    return n[i];
}
}
