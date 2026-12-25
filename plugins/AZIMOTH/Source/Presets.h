#pragma once
// AZIMOTH presets. A preset is the ROOM (shared by every linked track): mode, size, decay, pre-delay, materials, brightness,
// diffusion, width, and both EQs. Where a track sits (azimuth, elevation, distance), how much it sends, MIX, DUCK and the
// room link stay as they are: loading a preset on one track changes the room for the whole band, never the placement.
// Factory presets are below; user presets are files in the user's AZIMOTH/Presets folder.
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

namespace az
{
struct PresetBand { int type; float f, v, q = 0.7f; };      // type: 0 low shelf, 1 bell, 2 high shelf; v: x decay or dB
struct FactoryPreset
{
    const char* name; const char* desc;
    int mode; float size, decay, predelay;
    int walls, floor, ceiling;                               // material (Mat), -1 = the mode's own
    float bright, diffusion, width, lowcut, hicut;
    std::vector<PresetBand> decayEq, postEq;
    int era = 84;
    float mod = 0;                                           // tail modulation, %
    int shape = 0;                                           // the floor plan (Shapes.h)
    float level = 0;                                         // the reverb's level, dB (matched to the Pro-R renders)
    int preNote = -1;                                        // >= 0: the pre-delay is this note (preNoteNames) at the song's tempo
    float rt = 0;                                            // its decay at 1 kHz, seconds, measured (the browser's size tags; a test checks it)
    int mic = -1;                                            // >= 0: heard through this mic setup (MicSetup): the preset switches to MICS
    float micSpace = 2.0f, micHeight = 2.0f;                 //   its spacing (AB, DECCA TREE) and height, metres
    int micType = 0;                                         //   and the mics' type (MicType)
    float micOut = -60, micAmb = -60, micClose = -60;        //   the other positions' faders, dB (-60: off; MAIN stays at 0 dB)
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using B = PresetBand;
    static const std::vector<FactoryPreset> p {
        // name, description, mode, size, decay, pre-delay, walls, floor, ceiling, bright, diffusion, width, low cut, high cut, decay EQ, reverb EQ
        { "INIT", "The default room: a hall, decay from its materials, flat EQs", Hall, 1.0f, 0.0f, 0.0f, -1, -1, -1, 0, 50, 100, 120, 20000,
          { { 0, 150, 1 }, { 1, 1500, 1 }, { 2, 6000, 1 } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, 0, 0.0f, -1, 5.09f },

        // ---- rooms
        { "ROOM · NEUTRAL", "A plain, slightly dark room: puts things in a space without colouring them", Room, 0.99f, 1.46f, 3.6f, Drywall, Wood, Drywall, -20, 99, 84, 88, 16750,
          { { 1, 170, 0.8f, 1.0f }, { 2, 3000, 0.95f }, { 0, 250, 1.46f, 0.7f }, { 2, 4000, 1.13f, 0.7f } }, { { 1, 160, -2.0f, 1.0f }, { 2, 6000, -8.0f }, { 0, 150, 12.4f, 0.7f }, { 1, 600, 3.9f, 0.8f }, { 1, 2500, -4.7f, 0.8f }, { 2, 8000, -7.6f, 0.7f } }, 84, 0, 0, -7.7f, -1, 1.20f },
        { "ROOM · SMALL BRIGHT", "A small, lively room with a late start: brightens and widens", Room, 0.70f, 0.46f, 63.9f, Tile, Tile, Plaster, 40, 99, 94, 115, 13610,
          { { 0, 200, 1.3f }, { 1, 600, 0.5f, 1.0f }, { 2, 2000, 1.3f }, { 0, 250, 1.09f, 0.7f }, { 2, 4000, 1.56f, 0.7f } }, { { 1, 170, -6.0f, 1.0f }, { 2, 5500, -2.0f }, { 0, 150, 1.6f, 0.7f }, { 1, 600, 4.8f, 0.8f }, { 1, 2500, -3.9f, 0.8f }, { 2, 8000, -1.0f, 0.7f } }, 84, 0, 0, -10.2f, -1, 0.35f },
        { "ROOM · SUBTLE", "A short, soft room: glue more than reverb", Room, 1.51f, 0.64f, 0.0f, Drywall, Wood, Drywall, 20, 99, 101, 141, 15765,
          { { 2, 1000, 0.7f }, { 0, 250, 1.81f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 100, 2.0f, 1.0f }, { 1, 300, -3.0f, 0.8f }, { 2, 10000, -4.0f }, { 0, 150, 13.0f, 0.7f }, { 1, 2500, -2.0f, 0.8f }, { 2, 8000, 2.2f, 0.7f } }, 84, 0, 0, -8.1f, -1, 0.46f },
        { "ROOM · SUBTLE CHORUS", "A tiny room that moves: rich and wide, made for synths and pads", Room, 0.56f, 0.61f, 0.0f, Drywall, Wood, Plaster, 15, 99, 78, 151, 11398,
          { { 1, 160, 1.15f }, { 1, 550, 0.6f, 1.2f }, { 1, 2500, 1.6f, 0.5f }, { 2, 12000, 0.3f }, { 0, 250, 1.46f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 550, 2.0f, 0.8f }, { 2, 7000, -2.0f }, { 0, 150, 11.0f, 0.7f }, { 1, 600, 2.4f, 0.8f }, { 1, 2500, -1.7f, 0.8f }, { 2, 8000, -10.5f, 0.7f } }, 84, 45, 0, -9.6f, -1, 0.52f },
        { "ROOM · WARM WIDE", "A warm, wide room: body in the low mids, soft top", Chamber, 0.84f, 3.33f, 4.2f, Wood, Wood, Wood, -12, 72, 79, 120, 17591,
          { { 1, 250, 1.5f, 0.7f }, { 2, 6000, 0.7f }, { 0, 250, 1.16f, 0.7f }, { 2, 4000, 0.85f, 0.7f } }, { { 1, 1000, -1.0f, 0.8f }, { 2, 3000, -8.0f }, { 0, 150, 11.3f, 0.7f }, { 1, 600, 2.3f, 0.8f }, { 1, 2500, -2.6f, 0.8f }, { 2, 8000, -10.4f, 0.7f } }, 84, 0, 0, -3.6f, -1, 2.97f },

        { "ROOM · KICK EXTENSION", "A natural room behind a kick: longer, open top, the boxy 250 Hz taken out", Room, 1.24f, 1.13f, 1.0f, Wood, Wood, Drywall, 25, 99, 83, 192, 17067,
          { { 1, 250, 0.45f, 2.0f }, { 2, 4000, 1.2f }, { 0, 250, 1.69f, 0.7f }, { 2, 4000, 1.33f, 0.7f } }, { { 1, 250, -8.0f, 2.0f }, { 2, 4000, -3.0f }, { 0, 150, 13.6f, 0.7f }, { 1, 600, -2.1f, 0.8f }, { 1, 2500, 0.4f, 0.8f }, { 2, 8000, -0.6f, 0.7f } }, 84, 0, 0, -5.2f, -1, 0.96f },
        { "ROOM · DUBSTEP SNARE", "A punchy room for big snares: low-mid body, a soft top", Room, 1.64f, 1.30f, 5.6f, Wood, Wood, Plaster, 0, 99, 30, 54, 7525,
          { { 1, 230, 0.6f, 1.0f }, { 1, 5500, 0.65f, 0.5f }, { 0, 250, 1.18f, 0.7f }, { 2, 4000, 0.93f, 0.7f } }, { { 1, 230, 5.0f, 1.0f }, { 1, 2000, -3.0f, 1.0f }, { 0, 150, 6.0f, 0.7f }, { 1, 600, 4.0f, 0.8f }, { 1, 2500, -3.0f, 0.8f }, { 2, 8000, -2.3f, 0.7f } }, 84, 0, 0, -4.6f, -1, 1.06f },
        { "ROOM · LARGE PIANO", "A large, wide room for piano: open, even, a little presence", Room, 1.41f, 1.93f, 2.8f, Wood, Wood, Plaster, 25, 99, 80, 53, 19403,
          { { 0, 40, 0.3f }, { 1, 60, 1.55f, 0.9f }, { 1, 900, 0.8f, 1.0f }, { 1, 2500, 1.5f, 0.7f }, { 0, 250, 1.14f, 0.7f }, { 2, 4000, 1.52f, 0.7f } }, { { 1, 900, 3.0f, 1.0f }, { 2, 3000, 1.5f }, { 0, 150, 3.1f, 0.7f }, { 1, 600, 2.9f, 0.8f }, { 1, 2500, -1.4f, 0.8f }, { 2, 8000, -1.7f, 0.7f } }, 84, 0, 0, -5.8f, -1, 1.56f },

        // ---- studios
        { "STUDIO · DRUMS", "A tight live room for drums: punchy lows, no boom, a little sizzle", Room, 1.03f, 1.11f, 12.2f, Wood, Wood, Drywall, 20, 99, 86, 157, 11971,
          { { 0, 80, 0.55f }, { 1, 183, 1.23f, 0.64f }, { 2, 5000, 0.6f }, { 0, 250, 1.44f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 5000, 2.5f, 0.8f }, { 0, 150, 11.7f, 0.7f }, { 1, 600, 0.7f, 0.8f }, { 1, 2500, -3.9f, 0.8f }, { 2, 8000, 5.1f, 0.7f } }, 84, 0, 0, -6.7f, -1, 0.99f },
        { "STUDIO · A", "A studio live room: natural, a touch dark", Chamber, 1.25f, 0.75f, 7.0f, Wood, Wood, Panels, 18, 99, 91, 47, 14293,
          { { 1, 3000, 0.85f, 0.4f }, { 0, 250, 0.89f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 300, -2.0f, 1.0f }, { 1, 1800, -1.5f, 1.0f }, { 2, 6000, -9.0f }, { 0, 150, -3.8f, 0.7f }, { 1, 600, -1.3f, 0.8f }, { 1, 2500, -1.0f, 0.8f }, { 2, 8000, 4.7f, 0.7f } }, 84, 0, 0, -2.4f, -1, 0.71f },
        { "STUDIO · B", "A smaller, rounder studio room with a fat low-mid ring", Room, 1.06f, 1.61f, 1.0f, Wood, Wood, Drywall, 0, 63, 82, 122, 12572,
          { { 0, 80, 0.3f }, { 1, 140, 1.44f, 0.8f }, { 2, 4000, 0.8f }, { 0, 250, 1.41f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 900, -3.0f, 1.0f }, { 1, 4500, 2.0f, 0.8f }, { 0, 150, 6.8f, 0.7f }, { 1, 600, 3.3f, 0.8f }, { 1, 2500, -2.0f, 0.8f }, { 2, 8000, 0.3f, 0.7f } }, 84, 0, 0, -6.4f, -1, 1.42f },
        { "STUDIO · HORNS", "A bright, quick room for brass: no low end, an open top", Room, 1.63f, 1.74f, 0.0f, Wood, Wood, Drywall, 22, 99, 87, 97, 8052,
          { { 1, 1500, 1.08f, 0.5f }, { 0, 250, 1.25f, 0.7f }, { 2, 4000, 1.42f, 0.7f } }, { { 1, 1200, -1.5f, 0.8f }, { 1, 6000, 1.0f, 0.8f }, { 0, 150, 3.7f, 0.7f }, { 1, 600, -0.3f, 0.8f }, { 1, 2500, -3.0f, 0.8f }, { 2, 8000, 6.3f, 0.7f } }, 84, 0, 0, -3.5f, -1, 1.62f },

        { "STUDIO · ACOUSTIC GUITAR", "A studio room for acoustic guitar: clean and natural, a little low-mid bloom", Room, 0.92f, 1.00f, 0.9f, Wood, Wood, Drywall, 25, 52, 86, 131, 11971,
          { { 1, 230, 1.3f, 0.8f }, { 1, 1900, 0.75f, 1.0f }, { 2, 8000, 0.5f }, { 0, 250, 1.29f, 0.7f }, { 2, 4000, 1.69f, 0.7f } }, { { 1, 350, -1.5f, 1.0f }, { 1, 3000, -1.0f, 1.0f }, { 0, 150, 6.5f, 0.7f }, { 1, 600, 1.0f, 0.8f }, { 1, 2500, -6.4f, 0.8f }, { 2, 8000, -1.0f, 0.7f } }, 84, 0, 0, -5.2f, -1, 0.81f },
        { "STUDIO · BASS ROOM", "A room for bass: a warm 200 Hz bloom, no sub mud, no fizz", Room, 0.85f, 0.93f, 3.9f, Wood, Wood, Drywall, 0, 78, 62, 151, 3550,
          { { 0, 60, 0.4f }, { 1, 1000, 1.5f, 0.8f }, { 0, 250, 1.51f, 0.7f }, { 2, 4000, 1.59f, 0.7f } }, { { 1, 214, 7.3f, 0.9f }, { 1, 550, -4.0f, 1.0f }, { 1, 3000, 3.0f, 1.0f }, { 0, 150, 4.3f, 0.7f }, { 1, 600, 3.3f, 0.8f }, { 1, 2500, -4.2f, 0.8f }, { 2, 8000, -8.8f, 0.7f } }, 84, 0, 0, -7.3f, -1, 1.22f },
        { "STUDIO · WOODEN", "A wooden recording room: warm, dark, a late start, a dip in the boxy mids", Room, 0.51f, 0.89f, 32.3f, Wood, Wood, Wood, -25, 99, 52, 127, 3182,
          { { 0, 80, 0.4f }, { 1, 150, 1.65f, 1.0f }, { 0, 250, 1.28f, 0.7f }, { 2, 4000, 0.99f, 0.7f } }, { { 0, 150, 3.0f, 0.7f }, { 1, 700, -5.0f, 3.0f }, { 0, 150, 6.9f, 0.7f }, { 1, 600, 4.1f, 0.8f }, { 1, 2500, -12.8f, 0.8f }, { 2, 8000, -15.0f, 0.7f } }, 84, 0, 0, -7.6f, -1, 0.79f },

        // ---- mics: rooms after famous recording spaces (their published sizes and decay), each heard through the mic setup
        //      engineers use there. The preset switches the room to MICS (headphones / speakers: the button beside it)
        { "MICS · LONDON SCORING ROOM", "A big orchestral scoring room (about 28 x 16 x 12 m, 2.2 s) heard through a Decca tree over the conductor", Hall, 0.72f, 2.2f, 0.0f, Plaster, Wood, Plaster, 0, 85, 100, 30, 18000,
          { { 0, 150, 1.1f }, { 1, 1500, 1.0f }, { 2, 6000, 0.85f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 2.17f, MicDecca, 2.0f, 3.0f, MicSphere, -4, -8, -60 },
        { "MICS · LONDON CHURCH HALL", "A converted Victorian church, hexagonal, under its acoustic canopy (about 300 m2, just under 3 s): a wide Decca tree", Hall, 0.73f, 2.8f, 0.0f, Stone, Wood, Plaster, 5, 90, 105, 30, 17000,
          { { 0, 150, 1.15f }, { 1, 1500, 1.0f }, { 2, 6000, 0.8f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, Hexagon, 0.0f, -1, 2.73f, MicDecca, 2.4f, 3.5f, MicSphere, -5, -6, -60 },
        { "MICS · HOLLYWOOD SCORING STAGE", "A very large, treated film scoring stage (about 30 x 45 x 17 m, 2 s): a wide Decca tree high over the orchestra", Hall, 1.25f, 2.0f, 0.0f, Panels, Wood, Plaster, 0, 80, 100, 30, 18500,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.9f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 2.21f, MicDecca, 2.6f, 3.5f, MicSphere, -3, -9, -60 },
        { "MICS · LONDON ROCK ROOM", "A mid-size live room, wooden floor, high ceiling (about 18 x 12 x 7 m, 1.2 s): a spaced pair of omnis over the band", Chamber, 1.3f, 1.2f, 0.0f, Plaster, Wood, Plaster, 5, 75, 100, 40, 17000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.85f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 1.18f, MicAB, 1.0f, 2.5f, MicSmooth, -60, -8, -60 },
        { "MICS · NEW YORK WOOD ROOM", "A tall wood-panelled live room loved for drums (about 230 m2, a 10 m ceiling, 1.5 s): ORTF over the kit", Chamber, 1.45f, 1.5f, 0.0f, Wood, Wood, Wood, 10, 85, 100, 40, 17500,
          { { 0, 150, 1.05f }, { 1, 1500, 1.0f }, { 2, 6000, 0.8f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 1.30f, MicORTF, 2.0f, 2.2f, MicSmall },
        { "MICS · BERLIN BALLROOM", "An old ballroom with parquet and a coffered ceiling (about 266 m2, 7 m high, 1.7 s): a Blumlein pair hears the room behind", Chamber, 1.57f, 1.7f, 0.0f, Plaster, Wood, Plaster, 8, 80, 100, 35, 17500,
          { { 0, 150, 1.05f }, { 1, 1500, 1.0f }, { 2, 6000, 0.85f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 1.67f, MicBlumlein, 2.0f, 2.5f, MicRibbon },
        { "MICS · STONE STAIRWELL DRUMS", "Drums at the foot of a tall stone stairwell (about 3 m square, 12 m high), a spaced pair high above: the famous big, slow drum sound", Room, 1.0f, 2.4f, 0.0f, Stone, Stone, Plaster, 10, 60, 100, 50, 15000,
          { { 0, 150, 1.1f }, { 1, 1500, 1.0f }, { 2, 6000, 0.8f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, Stairwell, -16.0f, -1, 2.48f, MicAB, 0.8f, 6.0f, MicRibbon },   // (LEVEL -16 dB: a tall stone shaft gets loud fast)
        { "MICS · ECHO CHAMBER", "An underground concrete echo chamber (3.2 s): the send played in, a spaced pair of omnis at the far end", Chamber, 0.65f, 3.2f, 0.0f, Concrete, Concrete, Concrete, 5, 70, 100, 120, 12000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.75f } }, { { 1, 400, -2.0f, 0.8f }, { 1, 2000, 0, 0.8f }, { 2, 7000, -2.0f } }, 84, 0, ShoeBox, -6.0f, -1, 3.33f, MicAB, 1.2f, 1.5f, MicTube },   // (LEVEL -6 dB: a 3.2 s concrete chamber builds up)
        { "MICS · STONE CHAPEL", "A small stone chapel with a cross-shaped plan (3.5 s): NOS cardioids at the crossing", Hall, 0.55f, 3.5f, 0.0f, Stone, Stone, Plaster, 0, 80, 100, 40, 15000,
          { { 0, 150, 1.1f }, { 1, 1500, 1.0f }, { 2, 6000, 0.8f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, Cross, 0.0f, -1, 3.59f, MicNOS, 2.0f, 3.0f, MicSmall },
        { "MICS · SMALL LIVE ROOM", "A small wooden live room (0.6 s): a coincident XY pair, close and focused, safe in mono", Room, 1.0f, 0.6f, 0.0f, Wood, Wood, Drywall, 10, 90, 100, 60, 18000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.9f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 0.53f, MicXY, 2.0f, 1.8f, MicSmall },
        { "MICS · GARAGE DRUMS", "A concrete-floored garage (about 7 x 8 m, 0.9 s): a coincident pair of dynamics, punchy, mid-forward and a little trashy", Room, 1.2f, 0.9f, 0.0f, Drywall, Concrete, Drywall, 15, 70, 100, 60, 16000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.9f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 0.77f, MicXY, 2.0f, 1.5f, MicDynamic, -60, -60, -4 },
        { "MICS · GUITAR ROOM", "A small, wooden room for guitar amps (0.5 s): a Blumlein pair of ribbons, warm, the top smoothed off", Room, 0.9f, 0.5f, 0.0f, Wood, Wood, Panels, 0, 85, 100, 80, 14000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.9f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 0.51f, MicBlumlein, 2.0f, 1.2f, MicRibbon, -60, -60, -3 },
        { "MICS · BRASS ROOM", "A wooden live room for horns (0.8 s): NOS dynamics, the classic way to keep brass bright but not shrill", Room, 1.3f, 0.8f, 0.0f, Wood, Wood, Drywall, 10, 85, 100, 90, 17000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.9f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 0.70f, MicNOS, 2.0f, 1.8f, MicDynamic, -60, -60, -6 },
        { "MICS · VOCAL ROOM", "A small, treated vocal room (0.45 s): large tube condensers, close and present, a little proximity warmth", Room, 0.8f, 0.45f, 0.0f, Wood, Carpet, Panels, 5, 90, 100, 100, 18000,
          { { 0, 150, 1.0f }, { 1, 1500, 1.0f }, { 2, 6000, 0.95f } }, { { 0, 250, 0 }, { 1, 2000, 0, 0.8f }, { 2, 7000, 0 } }, 84, 0, ShoeBox, 0.0f, -1, 0.49f, MicXY, 2.0f, 1.7f, MicTube, -60, -60, -6 },

        // ---- halls
        { "HALL · CONCERT", "A modern concert hall: even and wide, the top fading early", Hall, 0.82f, 6.66f, 1.3f, Plaster, Wood, Plaster, 0, 99, 94, 47, 19403,
          { { 1, 200, 0.85f, 1.0f }, { 2, 4000, 0.45f }, { 0, 250, 0.98f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 180, -3.5f, 1.2f }, { 2, 800, -3.0f }, { 0, 150, 3.6f, 0.7f }, { 1, 600, 3.1f, 0.8f }, { 1, 2500, -1.8f, 0.8f }, { 2, 8000, -8.5f, 0.7f } }, 84, 0, 0, -1.6f, -1, 6.30f },
        { "HALL · PIANO", "A hall shaped for piano: the low mids bloom, the lowest lows stay out", Hall, 0.81f, 4.95f, 8.2f, Wood, Wood, Plaster, 18, 99, 91, 34, 19403,
          { { 0, 60, 0.4f }, { 1, 300, 1.4f, 0.5f }, { 2, 4000, 0.6f }, { 0, 250, 1.21f, 0.7f }, { 2, 4000, 1.54f, 0.7f } }, { { 1, 250, -1.0f, 0.8f }, { 2, 8000, -8.0f }, { 0, 150, 7.8f, 0.7f }, { 1, 600, 1.8f, 0.8f }, { 1, 2500, -2.4f, 0.8f }, { 2, 8000, 6.0f, 0.7f } }, 84, 0, 0, -2.7f, -1, 4.91f },
        { "HALL · SMALL DARK", "A small, dark hall: warm, thick, the highs gone quickly", Hall, 0.82f, 1.69f, 0.1f, Wood, Carpet, Wood, 0, 99, 109, 33, 15949,
          { { 2, 1500, 0.75f }, { 0, 250, 1.10f, 0.7f }, { 2, 4000, 1.89f, 0.7f } }, { { 0, 120, 5.0f }, { 2, 2000, -3.0f }, { 0, 150, 7.9f, 0.7f }, { 1, 600, 1.6f, 0.8f }, { 1, 2500, -1.1f, 0.8f }, { 2, 8000, -6.4f, 0.7f } }, 84, 0, 0, -4.2f, -1, 1.56f },
        { "HALL · ANTHEM", "A huge, bright hall for big synths: long, wide, scooped low mids", Hall, 0.84f, 5.73f, 2.2f, Plaster, Stone, Plaster, 30, 93, 95, 53, 19403,
          { { 2, 900, 0.65f }, { 0, 250, 0.80f, 0.7f }, { 2, 4000, 1.29f, 0.7f } }, { { 1, 80, 2.0f, 0.7f }, { 1, 300, -9.0f, 2.0f }, { 1, 1700, -3.0f, 1.0f }, { 1, 8000, -3.0f, 1.0f }, { 0, 150, -2.6f, 0.7f }, { 1, 600, -1.5f, 0.8f }, { 1, 2500, 1.5f, 0.8f }, { 2, 8000, 1.0f, 0.7f } }, 84, 0, 0, -0.7f, -1, 4.32f },
        { "HALL · STRINGS", "A bright, airy chamber for strings", Chamber, 1.27f, 2.93f, 10.1f, Plaster, Wood, Plaster, 28, 97, 115, 63, 13204,
          { { 1, 90, 1.15f }, { 1, 1100, 0.66f, 0.13f }, { 0, 250, 2.44f, 0.7f }, { 2, 4000, 1.92f, 0.7f } }, { { 1, 180, 1.0f, 0.8f }, { 1, 3500, -4.0f, 1.0f }, { 2, 10000, 2.0f }, { 0, 150, 4.5f, 0.7f }, { 1, 600, 1.6f, 0.8f }, { 1, 2500, -3.3f, 0.8f }, { 2, 8000, -0.3f, 0.7f } }, 84, 0, 0, -7.8f, -1, 1.89f },

        { "HALL · BALLAD SNARE", "A big, clean hall for ballad snares: long, the 250 Hz ring notched out", Hall, 1.10f, 3.90f, 0.0f, Wood, Wood, Plaster, 25, 99, 91, 46, 19403,
          { { 1, 250, 0.5f, 4.0f }, { 2, 6000, 1.25f }, { 0, 250, 1.05f, 0.7f }, { 2, 4000, 0.98f, 0.7f } }, { { 1, 250, -5.0f, 4.0f }, { 2, 5000, -3.0f }, { 0, 150, 0.6f, 0.7f }, { 1, 600, -1.4f, 0.8f }, { 2, 8000, 1.4f, 0.7f } }, 84, 0, 0, 0.2f, -1, 3.52f },
        { "HALL · 80S CINEMA", "A synthetic 80s cinema hall: lush, dark top, a ringing upper mid, no rumble", Hall, 0.96f, 8.89f, 4.6f, Plaster, Wood, Plaster, -10, 99, 52, 41, 8052,
          { { 1, 300, 0.75f, 1.0f }, { 1, 3000, 1.9f, 3.0f }, { 0, 250, 0.75f, 0.7f }, { 2, 4000, 0.71f, 0.7f } }, { { 1, 120, -12.0f, 3.0f }, { 1, 800, -5.0f, 0.7f }, { 1, 600, 5.3f, 0.8f }, { 1, 2500, 0.4f, 0.8f }, { 2, 8000, -14.3f, 0.7f } }, 84, 15, 0, 0.1f, -1, 8.28f },
        { "HALL · CINEMATIC SPACE", "An artificial cinematic space: long and huge, a sub swell and an upper-mid glint", Hall, 1.44f, 2.67f, 47.6f, Plaster, Stone, Plaster, -25, 99, 71, 41, 3617,
          { { 0, 250, 0.71f, 0.7f }, { 2, 4000, 0.34f, 0.7f } }, { { 1, 90, 8.0f, 1.0f }, { 1, 600, -10.0f, 0.7f }, { 1, 2465, 5.0f, 1.0f }, { 2, 8000, -10.0f }, { 0, 150, -3.7f, 0.7f }, { 1, 600, 7.8f, 0.8f }, { 1, 2500, -15.0f, 0.8f }, { 2, 8000, -9.2f, 0.7f } }, 84, 0, 0, -2.3f, -1, 2.87f },
        { "HALL · SOFT PADS & KEYS", "A very long, soft, moving hall for pads and keys: no low end in the tail", Hall, 1.91f, 3.29f, 20.0f, Plaster, Wood, Plaster, -30, 99, 99, 21, 5217,
          { { 0, 250, 0.3f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 0.89f, 0.7f } }, { { 1, 300, -5.0f, 1.0f }, { 1, 750, 4.0f, 1.0f }, { 1, 5000, -3.0f, 1.0f }, { 0, 150, -5.1f, 0.7f }, { 1, 600, 2.8f, 0.8f }, { 2, 8000, -4.2f, 0.7f } }, 84, 25, 0, -6.1f, -1, 3.31f },

        // ---- churches
        { "CHURCH · CATHEDRAL", "A cathedral: nine seconds of stone, a dark top, a warm swell underneath", Hall, 1.48f, 9.29f, 8.8f, Stone, Stone, Stone, 0, 81, 86, 39, 19403,
          { { 2, 3000, 0.5f, 0.56f }, { 0, 250, 1.89f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 0, 130, 6.0f }, { 2, 5000, -10.0f }, { 0, 150, 2.9f, 0.7f }, { 1, 600, 1.1f, 0.8f }, { 2, 8000, -6.8f, 0.7f } }, 84, 0, 0, 0.3f, -1, 9.53f },
        { "CHURCH · CHAPEL", "A small stone chapel: a singing upper mid, a soft top", Hall, 0.82f, 2.53f, 1.5f, Stone, Stone, Plaster, 0, 99, 87, 34, 19403,
          { { 1, 1600, 1.3f, 1.0f }, { 2, 5000, 0.45f }, { 0, 250, 0.96f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 230, -2.5f, 1.0f }, { 2, 4000, -1.0f }, { 1, 600, 2.8f, 0.8f }, { 1, 2500, -2.4f, 0.8f }, { 2, 8000, -10.5f, 0.7f } }, 84, 0, 0, -1.5f, -1, 3.12f },
        { "CHURCH · MEDIUM", "A medium church, dark and long, with the boxy notes cut out", Hall, 1.21f, 1.41f, 5.0f, Stone, Stone, Stone, -25, 63, 119, 51, 4676,
          { { 0, 300, 0.8f }, { 2, 3000, 1.05f }, { 0, 250, 1.25f, 0.7f }, { 2, 4000, 0.59f, 0.7f } }, { { 1, 250, -6.0f, 4.0f }, { 1, 500, -6.0f, 4.0f }, { 1, 1600, -5.0f, 1.0f }, { 2, 4000, 8.0f }, { 0, 150, 2.6f, 0.7f }, { 1, 600, 1.5f, 0.8f }, { 1, 2500, -5.9f, 0.8f }, { 2, 8000, -5.4f, 0.7f } }, 84, 0, 0, -5.7f, -1, 1.53f },

        // ---- plates
        { "PLATE · GOLD", "A golden plate: bright and smooth, a little low-mid weight", PlateM, 1.99f, 2.07f, 1.2f, -1, -1, -1, 30, 99, 104, 70, 19403,
          { { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 200, 1.5f, 0.8f }, { 1, 1500, -1.5f, 0.8f }, { 2, 5000, 3.0f }, { 0, 150, -2.3f, 0.7f }, { 1, 600, 2.5f, 0.8f }, { 1, 2500, -2.3f, 0.8f }, { 2, 8000, 3.2f, 0.7f } }, 84, 0, 0, -2.3f, -1, 2.07f },
        { "PLATE · PURE", "A clean, bright plate with nothing underneath", PlateM, 1.99f, 2.09f, 1.1f, -1, -1, -1, 28, 99, 104, 46, 19403,
          { { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 2, 3000, 4.0f }, { 0, 150, 2.4f, 0.7f }, { 1, 600, 0.4f, 0.8f }, { 1, 2500, -3.2f, 0.8f }, { 2, 8000, 2.9f, 0.7f } }, 84, 0, 0, -2.7f, -1, 2.09f },
        { "PLATE · SNARE", "A short plate for snares: no low end, a crack in the mids", PlateM, 1.99f, 1.00f, 0.0f, -1, -1, -1, 15, 99, 92, 120, 13204,
          { { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 250, -1.5f, 1.0f }, { 1, 1500, 1.0f, 0.8f }, { 0, 150, 4.8f, 0.7f }, { 1, 2500, -3.9f, 0.8f } }, 84, 0, 0, 0.3f, -1, 1.00f },
        { "PLATE · VOCAL GOLD", "A vocal plate with a late start, so the words stay in front", PlateM, 1.99f, 1.59f, 18.2f, -1, -1, -1, 10, 99, 99, 97, 18475,
          { { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 500, -1.0f, 0.8f }, { 1, 6000, -3.0f, 2.0f }, { 0, 150, 0.5f, 0.7f }, { 1, 600, 1.2f, 0.8f }, { 1, 2500, -0.7f, 0.8f }, { 2, 8000, 1.6f, 0.7f } }, 84, 0, 0, -1.4f, -1, 1.59f },

        // ---- vocal spaces
        { "VOCAL · CLEAR SPACE", "Space around a vocal without mud or hiss: low cut high, a mid dip", Room, 0.72f, 0.59f, 15.9f, Plaster, Wood, Plaster, 15, 79, 102, 205, 7903,
          { { 0, 200, 0.6f }, { 1, 450, 1.3f, 0.7f }, { 0, 250, 1.98f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 1400, -6.0f, 1.0f }, { 1, 4000, 1.0f, 0.8f }, { 0, 150, 1.4f, 0.7f }, { 1, 600, 1.5f, 0.8f }, { 1, 2500, 0.9f, 0.8f }, { 2, 8000, 6.4f, 0.7f } }, 84, 0, 0, -8.3f, -1, 0.65f },
        { "VOCAL · GLOSS", "A glossy, bright vocal room: a sheen up top, the sibilance kept down", Room, 0.79f, 0.73f, 12.0f, Tile, Wood, Plaster, 28, 99, 149, 122, 10408,
          { { 1, 8000, 0.6f, 3.0f }, { 2, 15000, 1.8f }, { 0, 250, 2.11f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 4500, 2.5f, 0.8f }, { 1, 8000, -4.0f, 3.0f }, { 0, 150, -2.6f, 0.7f }, { 1, 600, 0.9f, 0.8f }, { 1, 2500, -2.4f, 0.8f }, { 2, 8000, 8.0f, 0.7f } }, 84, 0, 0, -12.2f, -1, 0.72f },
        { "VOCAL · GOLD ROOM", "A warm room for vocals with a late start: body in the mids", Chamber, 0.95f, 2.70f, 17.0f, Wood, Wood, Plaster, 10, 99, 140, 167, 13204,
          { { 0, 80, 0.65f }, { 1, 500, 1.6f, 0.7f }, { 2, 5000, 0.75f }, { 0, 250, 2.11f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 500, -1.0f, 0.8f }, { 1, 8000, -3.0f, 2.0f }, { 0, 150, 8.5f, 0.7f }, { 1, 600, 2.0f, 0.8f }, { 1, 2500, -1.2f, 0.8f }, { 2, 8000, 1.6f, 0.7f } }, 84, 0, 0, -5.1f, -1, 2.99f },
        { "VOCAL · LARGE HALL", "A big hall for ballads: long lows, the esses kept out", Hall, 0.80f, 5.61f, 18.1f, Plaster, Wood, Plaster, 18, 99, 127, 190, 19403,
          { { 0, 1000, 1.3f }, { 1, 8000, 0.5f, 2.0f }, { 0, 250, 1.04f, 0.7f }, { 2, 4000, 1.66f, 0.7f } }, { { 1, 8000, -5.0f, 2.0f }, { 0, 150, 8.4f, 0.7f }, { 1, 600, 1.4f, 0.8f }, { 1, 2500, -2.7f, 0.8f }, { 2, 8000, -1.1f, 0.7f } }, 84, 0, 0, -1.5f, -1, 6.07f },
        { "VOCAL · RICH SPACE", "A short, rich, moving space for vocals", Room, 0.97f, 0.83f, 4.6f, Plaster, Wood, Plaster, 15, 99, 149, 178, 7438,
          { { 1, 250, 1.15f, 0.7f }, { 1, 8000, 0.45f, 1.5f }, { 0, 250, 1.78f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 1300, -3.0f, 1.0f }, { 0, 150, 8.6f, 0.7f }, { 1, 600, 0.4f, 0.8f }, { 1, 2500, -2.9f, 0.8f }, { 2, 8000, 6.0f, 0.7f } }, 84, 25, 0, -8.9f, -1, 0.83f },
        { "VOCAL · REFLECTIONS", "Early reflections only: presence and size without a tail", Room, 0.55f, 0.28f, 0.0f, Plaster, Wood, Drywall, 12, 99, 149, 101, 13204,
          { { 0, 90, 0.25f }, { 2, 6000, 0.2f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 800, -3.0f, 1.0f }, { 1, 5000, 3.0f, 0.8f }, { 0, 150, 1.3f, 0.7f }, { 1, 600, -0.6f, 0.8f }, { 1, 2500, 0.8f, 0.8f }, { 2, 8000, -0.4f, 0.7f } }, 84, 0, 0, -8.9f, -1, 0.26f },
        { "VOCAL · REFLECTIONS BRIGHT", "Bright early reflections: air and edge", Room, 0.54f, 0.22f, 7.4f, Tile, Wood, Plaster, 28, 87, 149, 93, 14733,
          { { 0, 80, 0.3f }, { 1, 5000, 1.4f, 0.8f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.63f, 0.7f } }, { { 1, 120, 4.0f, 0.6f }, { 1, 2000, -3.0f, 1.0f }, { 1, 8000, 3.0f, 1.0f }, { 0, 150, -1.7f, 0.7f }, { 1, 600, 3.4f, 0.8f }, { 1, 2500, 1.0f, 0.8f }, { 2, 8000, 5.2f, 0.7f } }, 84, 0, 0, -11.2f, -1, 0.22f },
        { "VOCAL · REFLECTIONS RICH", "Dense early reflections: thicker, wider", Room, 0.54f, 0.37f, 5.0f, Plaster, Wood, Plaster, 28, 99, 149, 110, 11398,
          { { 1, 7000, 0.4f, 1.0f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 0, 150, -1.8f, 0.7f }, { 1, 600, 2.0f, 0.8f } }, 84, 0, 0, -10.3f, -1, 0.36f },
        { "VOCAL · REFLECTIONS WARM", "Warm early reflections: the top falls away quickly", Room, 0.54f, 0.54f, 5.2f, Wood, Carpet, Wood, 0, 99, 149, 115, 19403,
          { { 0, 300, 1.5f }, { 2, 1500, 0.3f }, { 0, 250, 2.07f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 150, -6.0f, 1.0f }, { 1, 500, -2.0f, 1.0f }, { 0, 150, 4.5f, 0.7f }, { 1, 600, -2.7f, 0.8f }, { 1, 2500, -0.8f, 0.8f }, { 2, 8000, 1.3f, 0.7f } }, 84, 0, 0, -6.6f, -1, 0.36f },


        { "VOCAL · POWER SLAPBACK", "A tight slapback for power vocals: one quick wide echo, band-limited", Room, 0.82f, 0.03f, 116.9f, Plaster, Wood, Drywall, 30, 94, 136, 375, 7525,
          { { 1, 350, 1.25f, 0.5f }, { 1, 1500, 0.6f, 1.0f }, { 0, 250, 0.43f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 850, -3.0f, 3.0f }, { 0, 150, 15.0f, 0.7f }, { 1, 600, -2.2f, 0.8f }, { 1, 2500, -4.9f, 0.8f }, { 2, 8000, 2.6f, 0.7f } }, 84, 0, 0, -4.7f, -1, 0.02f },
        { "VOCAL · SLAP", "A short vocal slap: a warm, moving echo room, the top rolled off", Room, 0.90f, 0.89f, 55.1f, Wood, Wood, Drywall, 0, 99, 84, 210, 4968,
          { { 1, 280, 1.6f, 0.8f }, { 2, 3000, 0.6f }, { 0, 250, 1.36f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 0, 150, 15.0f, 0.7f }, { 1, 2500, -2.7f, 0.8f }, { 2, 8000, 1.8f, 0.7f } }, 84, 20, 0, -7.0f, -1, 0.82f },

        // ---- ambiences (short, for single drums, guitars and wide sheen)
        { "AMBIENCE · KICK", "A short ambience for kicks: weight without boom, the boxy mids cut", Room, 0.71f, 0.44f, 1.0f, Wood, Wood, Drywall, 20, 99, 88, 97, 15949,
          { { 1, 180, 0.6f, 1.0f }, { 1, 2850, 1.28f, 1.0f }, { 0, 250, 1.87f, 0.7f }, { 2, 4000, 1.71f, 0.7f } }, { { 0, 150, 4.0f, 0.7f }, { 1, 350, -12.0f, 1.2f }, { 1, 1300, 4.0f, 1.0f }, { 1, 4000, -3.0f, 0.8f }, { 0, 150, 6.2f, 0.7f }, { 1, 600, 1.6f, 0.8f }, { 1, 2500, -0.9f, 0.8f }, { 2, 8000, -5.4f, 0.7f } }, 84, 0, 0, -8.2f, -1, 0.39f },
        { "AMBIENCE · SNARE", "A tight, dark snare ambience: body and crack, no ring", Room, 0.79f, 0.18f, 2.5f, Wood, Wood, Drywall, -30, 93, 149, 97, 4036,
          { { 1, 400, 1.4f, 1.0f }, { 2, 5000, 0.85f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 400, -8.0f, 2.0f }, { 1, 4000, -3.0f, 2.0f }, { 0, 150, 3.1f, 0.7f }, { 1, 2500, -5.0f, 0.8f }, { 2, 8000, -12.7f, 0.7f } }, 84, 0, 0, -6.9f, -1, 0.17f },
        { "AMBIENCE · CLAP", "A clap ambience pushed back: a late start, a hollow, clean room", Room, 1.24f, 0.56f, 26.6f, Plaster, Wood, Drywall, 25, 99, 97, 61, 17591,
          { { 1, 1000, 0.6f, 1.0f }, { 2, 3000, 1.2f }, { 0, 250, 1.30f, 0.7f }, { 2, 4000, 1.40f, 0.7f } }, { { 1, 800, -10.0f, 1.5f }, { 1, 2700, -12.0f, 2.0f }, { 2, 8000, -8.0f }, { 0, 150, 3.4f, 0.7f }, { 1, 600, 4.2f, 0.8f }, { 1, 2500, -4.1f, 0.8f }, { 2, 8000, -4.0f, 0.7f } }, 84, 0, 0, -7.0f, -1, 0.32f },
        { "AMBIENCE · OPEN HAT", "A short, airy space for open hats: no low end, a soft top", Room, 0.98f, 0.30f, 4.4f, Wood, Wood, Drywall, 30, 99, 149, 269, 10728,
          { { 1, 400, 0.8f, 0.8f }, { 1, 9000, 0.75f, 1.0f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 1200, -5.0f, 1.5f }, { 2, 9000, -4.0f }, { 0, 150, 7.6f, 0.7f }, { 1, 600, 0.7f, 0.8f }, { 1, 2500, -1.9f, 0.8f }, { 2, 8000, -4.5f, 0.7f } }, 84, 0, 0, -6.9f, -1, 0.25f },
        { "AMBIENCE · CLOSED HAT", "A tiny bright space around closed hats", Room, 0.81f, 0.18f, 2.3f, Wood, Wood, Drywall, 30, 99, 136, 167, 9155,
          { { 2, 6000, 1.2f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.80f, 0.7f } }, { { 1, 4000, -1.5f, 2.0f }, { 0, 150, 4.5f, 0.7f }, { 1, 600, 1.7f, 0.8f }, { 2, 8000, 3.4f, 0.7f } }, 84, 0, 0, -8.8f, -1, 0.16f },
        { "AMBIENCE · FAT", "A short, fat room: the low mids ring a little longer", Room, 0.66f, 0.43f, 1.6f, Wood, Wood, Drywall, 20, 99, 94, 151, 7903,
          { { 1, 250, 1.8f, 1.0f }, { 1, 1000, 0.85f, 1.0f }, { 0, 250, 1.41f, 0.7f }, { 2, 4000, 1.94f, 0.7f } }, { { 1, 250, -2.0f, 1.0f }, { 1, 3000, -1.5f, 1.0f }, { 0, 150, 6.6f, 0.7f }, { 1, 600, -0.9f, 0.8f }, { 1, 2500, -2.7f, 0.8f }, { 2, 8000, 4.1f, 0.7f } }, 84, 0, 0, -7.0f, -1, 0.33f },
        { "AMBIENCE · DEEP", "A deep, short ambience: a warm low-mid push, a hollow cut above it", Room, 0.92f, 0.07f, 4.6f, Wood, Wood, Drywall, 0, 99, 149, 88, 13204,
          { { 0, 200, 0.25f }, { 1, 1700, 1.2f, 0.8f }, { 2, 3500, 0.25f }, { 0, 250, 0.40f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 230, 3.0f, 1.0f }, { 1, 600, -9.0f, 1.2f }, { 0, 150, 5.0f, 0.7f }, { 1, 600, -1.6f, 0.8f }, { 1, 2500, -1.8f, 0.8f }, { 2, 8000, -4.7f, 0.7f } }, 84, 0, 0, -10.0f, -1, 0.06f },
        { "AMBIENCE · LIVELY", "A lively little room: mid-forward, no lows, no fizz", Room, 0.79f, 0.41f, 5.7f, Plaster, Wood, Drywall, 20, 99, 52, 352, 4968,
          { { 1, 1500, 1.14f, 0.5f }, { 2, 8000, 0.7f }, { 0, 250, 1.54f, 0.7f }, { 2, 4000, 1.52f, 0.7f } }, { { 1, 300, -6.0f, 1.0f }, { 0, 150, 8.1f, 0.7f }, { 1, 600, -3.2f, 0.8f }, { 1, 2500, -5.4f, 0.8f }, { 2, 8000, 11.8f, 0.7f } }, 84, 0, 0, -1.7f, -1, 0.43f },
        { "AMBIENCE · SLAPBACK", "A slapback: one wide echo off a far wall, a notch where it would bite", Room, 1.00f, 0.12f, 74.0f, Plaster, Wood, Drywall, 30, 81, 149, 122, 6421,
          { { 0, 150, 0.7f }, { 0, 250, 2.48f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 300, -3.0f, 0.8f }, { 1, 2600, -12.0f, 4.0f }, { 2, 5000, 4.0f }, { 0, 150, 1.6f, 0.7f }, { 1, 600, 5.4f, 0.8f }, { 1, 2500, -2.3f, 0.8f }, { 2, 8000, -6.6f, 0.7f } }, 84, 0, 0, -15.0f, -1, 0.11f },
        { "AMBIENCE · BRIGHT WIDE EXCITER", "Not a room: a long, clean, very wide sheen that adds air and size", Hall, 1.14f, 1.58f, 8.3f, -1, -1, -1, 30, 61, 149, 25, 11058,
          { { 1, 2500, 0.65f, 1.0f }, { 0, 250, 0.83f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 500, -10.0f, 0.8f }, { 2, 12000, 8.0f }, { 0, 150, -2.7f, 0.7f }, { 1, 600, 5.6f, 0.8f }, { 1, 2500, 2.3f, 0.8f }, { 2, 8000, -15.0f, 0.7f } }, 84, 0, 0, -6.7f, -1, 1.43f },
        { "AMBIENCE · GUITAR FAT", "For rhythm guitars: a short, fat, band-limited room that thickens", Room, 0.84f, 0.50f, 4.8f, Wood, Wood, Drywall, 15, 99, 116, 151, 2462,
          { { 0, 300, 2.0f }, { 2, 4000, 0.6f }, { 0, 250, 1.15f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 200, 4.0f, 0.7f }, { 1, 1500, 3.0f, 1.0f }, { 0, 150, 9.7f, 0.7f }, { 1, 600, 1.1f, 0.8f }, { 1, 2500, -3.5f, 0.8f }, { 2, 8000, -3.3f, 0.7f } }, 84, 0, 0, -7.6f, -1, 0.44f },
        { "AMBIENCE · GUITAR RICH", "For rhythm guitars: rich low mids, a little movement, a late start", Room, 0.82f, 0.30f, 17.1f, Wood, Wood, Drywall, 20, 98, 108, 160, 8457,
          { { 1, 220, 1.7f, 0.8f }, { 1, 1900, 0.5f, 1.2f }, { 0, 250, 1.43f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 1, 220, 4.0f, 0.8f }, { 0, 150, 10.0f, 0.7f }, { 1, 600, 0.6f, 0.8f }, { 1, 2500, -4.0f, 0.8f }, { 2, 8000, 3.6f, 0.7f } }, 84, 20, 0, -7.6f, -1, 0.22f },
        { "AMBIENCE · GUITAR WIDE", "For rhythm guitars: a wide, even short room with a little presence", Room, 0.63f, 0.35f, 5.3f, Wood, Wood, Drywall, 0, 99, 136, 192, 7082,
          { { 1, 280, 1.35f, 0.8f }, { 1, 3300, 0.75f, 1.2f }, { 0, 250, 1.77f, 0.7f }, { 2, 4000, 1.84f, 0.7f } }, { { 1, 6500, 2.0f, 1.0f }, { 0, 150, 8.2f, 0.7f }, { 1, 2500, -3.2f, 0.8f }, { 2, 8000, 1.1f, 0.7f } }, 84, 0, 0, -7.1f, -1, 0.32f },

        { "AMBIENCE · DRUM SLAP", "A drum slap: an echo a sixteenth later, a short band-limited room", Room, 0.79f, 0.46f, 96.2f, Plaster, Wood, Drywall, 25, 99, 43, 248, 2537,
          { { 1, 240, 1.15f, 0.9f }, { 0, 250, 1.13f, 0.7f }, { 2, 4000, 1.78f, 0.7f } }, { { 0, 150, 15.0f, 0.7f }, { 1, 600, -5.6f, 0.8f }, { 1, 2500, -6.6f, 0.8f }, { 2, 8000, 15.0f, 0.7f } }, 84, 0, 0, -1.0f, -1, 0.44f },
        { "AMBIENCE · DRUM ECHO GROOVE", "A grooving drum echo: an eighth later, a short band-limited room", Room, 0.90f, 0.49f, 197.7f, Plaster, Wood, Drywall, 25, 82, 46, 248, 2585,
          { { 1, 240, 1.15f, 0.9f }, { 2, 2500, 0.55f }, { 0, 250, 1.24f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 0, 150, 15.0f, 0.7f }, { 1, 600, -6.4f, 0.8f }, { 1, 2500, -6.4f, 0.8f }, { 2, 8000, 15.0f, 0.7f } }, 84, 0, 0, -2.0f, -1, 0.46f },
        { "AMBIENCE · 8TH NOTE FILLER", "A pleasant eighth-note filler: a soft echo-room that fills the gaps", Room, 0.99f, 1.02f, 207.0f, Plaster, Wood, Drywall, 30, 99, 54, 167, 5648,
          { { 1, 200, 1.3f, 0.6f }, { 1, 700, 0.3f, 4.0f }, { 2, 2000, 1.6f }, { 0, 250, 0.97f, 0.7f }, { 2, 4000, 1.04f, 0.7f } }, { { 1, 1500, 2.0f, 0.8f }, { 1, 3500, -3.0f, 1.0f }, { 0, 150, 6.7f, 0.7f }, { 1, 600, 1.4f, 0.8f }, { 1, 2500, -1.5f, 0.8f }, { 2, 8000, 2.4f, 0.7f } }, 84, 0, 0, -3.5f, -1, 0.79f },
        { "AMBIENCE · HAT SHUFFLE", "An open-hat shuffle: a dotted echo-room, narrow and moving, no lows", Room, 0.99f, 2.05f, 254.8f, Plaster, Wood, Drywall, 30, 22, 12, 185, 19403,
          { { 1, 400, 0.8f, 1.0f }, { 1, 1200, 1.2f, 0.8f }, { 0, 250, 1.17f, 0.7f }, { 2, 4000, 1.33f, 0.7f } }, { { 1, 1900, -4.0f, 1.5f }, { 1, 5500, 3.0f, 1.0f }, { 0, 150, 8.8f, 0.7f }, { 1, 600, 2.0f, 0.8f }, { 1, 2500, -2.8f, 0.8f }, { 2, 8000, -2.8f, 0.7f } }, 84, 15, 0, -4.8f, -1, 2.11f },

        // ---- shaped rooms (the floor plan is part of the room)
        { "SHAPE · FAN AUDITORIUM", "A modern fan-shaped hall: angled side walls spread the reflections, an even, open sound", Hall, 0.9f, 0.0f, 8.0f, Wood, Wood, Plaster, 10, 50, 130, 60, 20000,
          { { 2, 5000, 0.6f } }, { { 1, 250, -1.5f, 0.8f } }, 84, 0, Fan, 0.0f, -1, 2.78f },
        { "SHAPE · OPERA HORSESHOE", "An opera house: the curved back and boxes, close and warm, the voice carried", Hall, 0.7f, 0.0f, 6.0f, Wood, Wood, Plaster, 5, 55, 125, 80, 20000,
          { { 0, 150, 0.85f }, { 2, 4000, 0.6f } }, { { 1, 2500, 1.5f, 0.8f } }, 84, 0, Horseshoe, 0.0f, -1, 2.38f },
        { "SHAPE · VINEYARD HALL", "A vineyard concert hall: no two walls parallel, dense and wrap-around", Hall, 1.0f, 0.0f, 10.0f, Wood, Wood, Plaster, 12, 60, 140, 40, 20000,
          { { 2, 5000, 0.65f } }, { { 1, 200, -1.0f, 0.8f } }, 84, 0, Vineyard, 0.0f, -1, 3.16f },
        { "SHAPE · ARENA", "An oval arena: big, the curved walls gathering echoes in places", Hall, 1.4f, 0.0f, 12.0f, Concrete, Concrete, Panels, 0, 40, 140, 80, 16000,
          { { 2, 3000, 0.55f } }, { { 1, 400, -2.0f, 1.0f } }, 84, 0, Arena, 0.0f, -1, 2.72f },
        { "SHAPE · DOME", "A round stone rotunda under a high ceiling: the curve focuses and rings", Chamber, 1.4f, 0.0f, 4.0f, Stone, Stone, Plaster, 5, 35, 130, 60, 20000,
          { { 2, 4000, 0.6f } }, { { 1, 300, -2.0f, 1.0f } }, 84, 0, Dome, 0.0f, -1, 5.95f },
        { "SHAPE · L-ROOM", "A room round a corner: tracks in the other arm come through the room, dulled", Room, 1.3f, 0.0f, 2.0f, Plaster, Wood, Plaster, 0, 45, 120, 80, 20000,
          {}, { { 2, 6000, -2.0f } }, 84, 0, LShape, 0.0f, -1, 1.17f },
        { "SHAPE · HALLWAY", "A long, narrow corridor: plaster walls that flutter, a low ceiling", Room, 1.0f, 0.0f, 0.0f, Plaster, Tile, Drywall, 10, 30, 110, 80, 20000,
          {}, { { 2, 7000, -2.0f } }, 84, 0, Hallway, 0.0f, -1, 1.02f },
        { "SHAPE · TUNNEL", "A concrete tunnel: long, hard, the echo running away from you", Hall, 1.0f, 0.0f, 0.0f, Concrete, Concrete, Concrete, -5, 25, 120, 60, 16000,
          { { 2, 4000, 0.7f } }, { { 1, 250, 2.0f, 0.8f } }, 84, 0, Tunnel, 0.0f, -1, 4.72f },
        { "SHAPE · STAIRWELL", "A concrete stairwell: a small floor, a long way up, ringing", Chamber, 1.0f, 0.0f, 0.0f, Concrete, Concrete, Concrete, 5, 35, 110, 90, 20000,
          {}, { { 1, 900, 1.5f, 1.0f } }, 84, 0, Stairwell, 0.0f, -1, 2.78f },
        { "SHAPE · HEXAGON", "A wooden hexagon: six angled walls, warm and even", Chamber, 1.0f, 0.0f, 3.0f, Wood, Wood, Wood, 5, 50, 130, 70, 20000,
          { { 0, 150, 0.8f } }, { { 2, 6000, -2.0f } }, 84, 0, Hexagon, 0.0f, -1, 1.07f },
        { "SHAPE · PARKING GARAGE", "An underground car park: concrete, huge and very low, a long grey wash", Hall, 1.0f, 0.0f, 0.0f, Concrete, Concrete, Concrete, -15, 40, 140, 80, 14000,
          { { 2, 3000, 0.6f } }, { { 1, 300, -2.0f, 1.0f } }, 84, 0, Parking, 0.0f, -1, 3.30f },
        { "SHAPE · CROSS CHURCH", "A cruciform church: a long stone nave, a wide transept, high", Hall, 0.9f, 0.0f, 6.0f, Stone, Stone, Stone, -10, 45, 135, 40, 20000,
          { { 2, 3000, 0.55f } }, { { 0, 150, 3.0f }, { 2, 5000, -6.0f } }, 84, 0, Cross, 0.0f, -1, 5.03f },
        // ---- special
        { "VINTAGE · WARM", "An 80s digital box: grainy, warm, a moving mid ring", Vintage, 0.71f, 0.97f, 0.0f, -1, -1, -1, 8, 99, 132, 110, 12959,
          { { 1, 500, 1.55f, 0.7f }, { 2, 8000, 0.65f }, { 0, 250, 0.64f, 0.7f }, { 2, 4000, 1.98f, 0.7f } }, { { 2, 2000, -8.0f }, { 1, 600, 2.4f, 0.8f }, { 2, 8000, -9.2f, 0.7f } }, 84, 0, 0, 0.0f, -1, 1.15f },
    };
    return p;
}

inline juce::String nameOf (const FactoryPreset& f) { return juce::String (juce::CharPointer_UTF8 (f.name)); }   // (the names are UTF-8: "·")

// set a parameter (by ID) with a gesture, in its own units
inline void setP (juce::AudioProcessorValueTreeState& s, const juce::String& id, float v)
{
    if (auto* p = s.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v))); p->endChangeGesture(); }
}

inline void applyPreset (juce::AudioProcessorValueTreeState& s, const FactoryPreset& f)
{
    setP (s, "mode", (float) f.mode); setP (s, "size", f.size); setP (s, "decay", f.decay); setP (s, "predelay", f.predelay);
    setP (s, "walls", (float) (f.walls + 1)); setP (s, "floor", (float) (f.floor + 1)); setP (s, "ceiling", (float) (f.ceiling + 1));
    for (auto* w : { "wallL", "wallR", "wallB", "wallF" }) setP (s, w, 0);
    setP (s, "era", f.era == 78 ? 0.0f : f.era == 92 ? 2.0f : 1.0f); setP (s, "twang", 35);
    setP (s, "bright", f.bright); setP (s, "diffusion", f.diffusion); setP (s, "width", f.width);
    setP (s, "lowcut", f.lowcut); setP (s, "hicut", f.hicut); setP (s, "heat", 0); setP (s, "tree", 0); setP (s, "treeAmt", 100); setP (s, "tail", 0); setP (s, "mod", f.mod); setP (s, "shape", (float) f.shape); setP (s, "rlevel", f.level); setP (s, "preSync", f.preNote >= 0 ? 1.0f : 0.0f); if (f.preNote >= 0) setP (s, "preNote", (float) f.preNote);
    if (f.mic >= 0) { setP (s, "render", 2); setP (s, "micSetup", (float) f.mic); setP (s, "micSpace", f.micSpace); setP (s, "micHeight", f.micHeight); setP (s, "micType", (float) f.micType); setP (s, "micMain", 0); setP (s, "micOut", f.micOut); setP (s, "micAmb", f.micAmb); setP (s, "micClose", f.micClose); }
    for (int i = 0; i < kDecayBands; ++i)
    {
        const juce::String id = "d" + juce::String (i + 1);
        const bool on = i < (int) f.decayEq.size();
        const PresetBand b = on ? f.decayEq[(size_t) i] : PresetBand { 1, 1000, 1.0f };
        setP (s, id + "type", (float) b.type); setP (s, id + "f", b.f); setP (s, id + "m", b.v * 100.0f); setP (s, id + "q", b.q); setP (s, id + "on", on ? 1.0f : 0.0f);
    }
    for (int i = 0; i < kPostBands; ++i)
    {
        const juce::String id = "p" + juce::String (i + 1);
        const bool on = i < (int) f.postEq.size();
        const PresetBand b = on ? f.postEq[(size_t) i] : PresetBand { 1, 1000, 0.0f, 0.8f };
        setP (s, id + "type", (float) b.type); setP (s, id + "f", b.f); setP (s, id + "g", b.v); setP (s, id + "q", b.q); setP (s, id + "on", on ? 1.0f : 0.0f);
    }
    s.state.setProperty ("presetName", nameOf (f), nullptr);
}

// user presets: the room's parameters (the shared ones), saved as a small XML file
inline juce::File userPresetDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                 .getChildFile ("Application Support")
#endif
                 .getChildFile ("AZIMOTH").getChildFile ("Presets");
    d.createDirectory();
    return d;
}
} // namespace az
