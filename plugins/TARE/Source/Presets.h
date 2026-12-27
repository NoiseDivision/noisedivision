// TARE's factory presets: a name and the settings that differ from the default. A preset never touches TRIM, GAIN,
// MATCH PAIR or MUTE ON STOP: those belong to the track.
#pragma once
namespace tare
{
struct PresetValue { const char* id; float value; };
struct Preset { const char* name; PresetValue v[8]; };
static const Preset kPresets[] = {
    { "DEFAULT, NOTHING CHANGED",        { } },
    { "BASS IN THE MIDDLE, 120 HZ",      { { "bassOn", 1 }, { "bassHz", 120 }, { "bassMode", 0 } } },
    { "BASS IN THE MIDDLE, KEEP ITS LEVEL", { { "bassOn", 1 }, { "bassHz", 120 }, { "bassMode", 3 } } },
    { "SUB ONLY IN THE MIDDLE, 60 HZ",   { { "bassOn", 1 }, { "bassHz", 60 }, { "bassMode", 0 } } },
    { "MONO",                            { { "mono", 1 } } },
    { "NARROWER",                        { { "width", 70 } } },
    { "WIDER",                           { { "width", 130 } } },
    { "WIDER, BASS IN THE MIDDLE",       { { "width", 140 }, { "bassOn", 1 }, { "bassHz", 150 }, { "bassMode", 3 } } },
    { "RUMBLE OUT, 30 HZ",               { { "lowCut", 30 }, { "dc", 1 } } },
    { "VOICE CLEAN-UP, 80 HZ",           { { "lowCut", 80 }, { "dc", 1 } } },
    { "TELEPHONE BAND",                  { { "lowCut", 300 }, { "highCut", 3400 }, { "mono", 1 } } },
    { "FLIP POLARITY",                   { { "polL", 1 }, { "polR", 1 } } },
    { "SWAP LEFT AND RIGHT",             { { "swap", 1 } } },
    { "TREE: NARROW LOWS, CLOSED TOP",     { { "bands", 1 }, { "bw1", 50 }, { "bw2", 120 }, { "bw3", 100 }, { "bw4", 125 }, { "bw5", 25 } } },
    { "TREE: MONO LOWS, CLOSED TOP",     { { "bands", 1 }, { "bw2", 120 }, { "bw4", 125 }, { "bw5", 25 }, { "bassOn", 1 }, { "bassHz", 90 } } },   // BASS MONO SUM (the default mode) makes the lows mono
    // a mastering shape: mono under about 200 Hz, the harsh 4-5 kHz narrower (side about -3 dB), the air above 10 kHz wider
    // (side about +2 to +3 dB); measured on decorrelated noise, the middle unchanged everywhere
    { "MONO LOWS, CALM 4-5 KHZ, WIDE AIR", { { "bands", 1 }, { "bw4", 70 }, { "bw5", 130 }, { "bxo3", 3000 }, { "bxo4", 6500 }, { "bassOn", 1 }, { "bassHz", 200 } } },
};
static constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
}
