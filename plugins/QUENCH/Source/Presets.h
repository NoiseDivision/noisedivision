#pragma once
#include "QuenchDSP.h"
#include <vector>

namespace qn
{
// A preset is a job, how far the knob is turned and a character. Everything else is worked out from the track.
struct Preset { const char* cat; const char* name; int job; float amount; int character; };
inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> p = {
        { "START",   "DEFAULT",                          Level,   50, Clean },
        { "VOCALS",  "LEAD VOCAL, STEADY AND CLOSE",     Level,   62, Clean },
        { "VOCALS",  "BACKING VOCALS, TUCKED IN",        Level,   72, Warm },
        { "VOCALS",  "RAP VOCAL, RIGHT UP FRONT",        UpFront, 60, Clean },
        { "VOCALS",  "SPOKEN WORD, EVEN",                Level,   55, Clean },
        { "DRUMS",   "KICK, MORE THUMP",                 Punch,   55, Clean },
        { "DRUMS",   "SNARE, MORE CRACK",                Punch,   65, Grit },
        { "DRUMS",   "OVERHEADS, PEAKS TAMED",           Tame,    45, Clean },
        { "DRUMS",   "ROOM MICS, CRUSHED",               UpFront, 90, Grit },
        { "DRUMS",   "DRUM BUS, GLUED",                  Glue,    50, Warm },
        { "BASS",    "BASS, EVERY NOTE THE SAME",        Level,   68, Warm },
        { "BASS",    "808, HELD DOWN",                   Tame,    50, Clean },
        { "PLAYED",  "ACOUSTIC GUITAR, EVEN STRUM",      Level,   50, Clean },
        { "PLAYED",  "ELECTRIC GUITAR, THICK",           Glue,    60, Warm },
        { "PLAYED",  "PIANO, ONLY THE PEAKS",            Tame,    40, Clean },
        { "PLAYED",  "SYNTH PLUCK, PUNCHY",              Punch,   50, Clean },
        { "MIX",     "MIX BUS, GENTLE",                  Glue,    35, Clean },
    };
    return p;
}
// what a job listens to: low cut (Hz), bell (Hz, dB)
struct Ear { float low, hz, db; };
inline Ear ear (int job)
{
    static const Ear e[kJobs] = { { 90, 3000, 0 }, { 120, 3000, 0 }, { 60, 4000, 4 }, { 110, 3000, 3 }, { 130, 3000, 0 } };
    return e[std::clamp (job, 0, (int) kJobs - 1)];
}
}
