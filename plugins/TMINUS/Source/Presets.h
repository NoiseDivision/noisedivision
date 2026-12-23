// T-MINUS's missions (presets), in sections by the size of the build. Names say how they sound.
#pragma once
namespace tminus
{
struct Preset { const char* section; const char* name; float filter, filterCurve; int roll; float pitch, space, width, grit, rise, noise, dryFade, noisePan = 0, noiseFilter = 100, riseStart = 0, tone = 28, echo = 0; int echoTime = 0; float dim = 0; int toneWave = 0; float detune = 100; int slope = 3; float phaser = 0, flanger = 0; };
// filter: how far the high-pass climbs (0..100 %: 100 reaches 20 kHz, 90 about 10 kHz, 50 about 600 Hz); filterCurve: how late it climbs (0 evenly, 2.5 late, 4 very late);
// roll: the fastest repeat (0 off, 1 1/4, 2 1/8, 3 1/16, 4 1/32); pitch: how far the riser's tone glides up, in semitones (0..60);
// space, width, grit, rise, noise (the riser's noise level), dryFade: 0..100 % (dryFade 100: the dry track 30 dB down at the top, the space stays)
// noisePan: how far the riser's noise swings between the sides (0..100 %: 30 about 4 dB, 100 all the way; off unless a mission sets it); noiseFilter: how far the riser follows FILTER (100 all the way); riseStart: the THRUST where the riser comes in (0..90 %);
// echo: the ECHO's level (0..100 %), echoTime: 0 off, 1 1/16, 2 1/8, 3 3/16, 4 1/4 (the hard references echo in eighths);
// phaser, flanger: their depths (0..100 %; 0 in the missions);
// slope: FILTER's slope, 0 6, 1 12, 2 18, 3 24 (all the missions), 4 36, 5 48 dB per octave;
// toneWave: the riser's tone, 0 sine, 1 saw; detune: its seven voices' spread (0..100 %: 0 one steady voice, no beating);
// dim: DIM's depth (0..100 %: 100 turns everything 24 dB down at the top; 0 in every mission, it's yours to set);
// tone: the riser's sine level (0..100 %, squared: 28 about 19 dB under full noise, 100 about 4 dB over it)
// The sections follow how hard the build is: SOUNDING ROCKETS soft, ORBITAL medium, HEAVY LIFT hard, SUPER HEAVY extreme;
// within each section the lightest comes first.
inline const Preset kPresets[] = {
    //                                              filter curve roll pitch space width grit rise air  dry
    { "",                 "INIT",                   50,  4.0f, 0, 12,  70,  20,   0,  45, 60,  10 },    // (the same as SOFT GLOW: a gentle start to build up from)
    { "SOUNDING ROCKETS", "SOFT FOCUS",             50,  4.0f, 0, 12,  70, -20,   0,  45, 60,  10,   0, 100, 0, 28,  0, 0, 5 },    // (SOFT GLOW, a little narrower and dimmed into the drop)
    { "SOUNDING ROCKETS", "SOFT GLOW",              50,  4.0f, 0, 12,  70,  20,   0,  45, 60,  10 },
    { "SOUNDING ROCKETS", "LIGHT LIFT",             50,  4.0f, 0,  8,  85,  40,   0,  35, 70,  65 },
    { "SOUNDING ROCKETS", "VOCAL LIFT",             45,  4.5f, 0,  8,  90,  50,   0,  30, 50,  70 },
    { "SOUNDING ROCKETS", "HAZE",                   50,  4.0f, 0, 10, 100,  60,   0,  40, 80,  80 },
    { "ORBITAL",          "HOUSE BUILD",            88,   1.0f, 0, 14,  32,  45,   5,  40, 70,   0 },
    { "ORBITAL",          "CLUB CLIMB",             90,   1.0f, 0, 16,  35,  50,  10,  45, 60,   0 },
    { "ORBITAL",          "BRIGHT CLIMB",           92,  0.6f, 0, 20,  40,  60,  10,  50, 65,   0 },
    { "ORBITAL",          "WIDE OPEN",              85,   1.0f, 0, 16,  45,  90,   5,  45, 65,  15 },
    { "HEAVY LIFT",       "BASS HOUSE PRESSURE",   100,  2.3f, 2, 24,  75,  70,  40,  50, 60,  40, 0, 100, 0, 28, 70, 2 },
    { "HEAVY LIFT",       "FESTIVAL CLIMB",        100,  2.5f, 1, 24,  85,  80,  20,  55, 55,  45,  30, 100, 0, 28, 70, 2 },    // (its riser after the BROKEN TEETH reference: panned)
    { "HEAVY LIFT",       "BIG ROOM",              100,  2.5f, 2, 24,  85,  80,  30,  60, 45,  50, 0, 100, 0, 28, 70, 2 },
    { "HEAVY LIFT",       "TRANCE ASCENT",         100,  2.8f, 1, 24,  95,  90,  15,  65, 35,  55, 0, 100, 0, 28, 70, 2 },
    { "SUPER HEAVY",      "HARD RAMP",             100,  2.2f, 2, 34,  85,  90,  50,  60, 40,  50, 0, 100, 0, 28, 80, 2 },
    { "SUPER HEAVY",      "MAXIMUM PRESSURE",      100,  2.3f, 2, 30,  90, 100,  60,  60, 60,  60, 0, 100, 0, 28, 80, 2 },
    { "SUPER HEAVY",      "FULL THRUST",           100,  2.5f, 2, 32, 100, 100,  40,  65, 50,  55, 0, 100, 0, 28, 80, 2 },
    { "SUPER HEAVY",      "DEEP SPACE LAUNCH",     100,  2.8f, 1, 36, 100, 100,  30,  75, 30,  60, 0, 100, 0, 28, 80, 2 },
    { "SUPER HEAVY",      "WHITEOUT",              100,  2.5f, 2, 48, 100, 100,  35,  75, 25,  60,  50, 55,  0, 22, 80, 2 },    // (tuned by ear in the DAW)
};
constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
inline const char* kSections[] = { "SOUNDING ROCKETS", "ORBITAL", "HEAVY LIFT", "SUPER HEAVY" };
inline const char* sectionNote (int i)
{
    static const char* n[] = { "small: a lift for a loop, a vocal or a short section", "medium: club builds, 8 to 16 bars", "large: festival builds and big drops", "extreme: everything at full thrust" };
    return n[i];
}
}
