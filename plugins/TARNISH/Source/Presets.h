// TARNISH presets. A preset is a medium, how far the knob takes each of the eight stages (at 50 and at 100), and the drawer's choices.
// Stage order: DRIVE, DRIFT, BAND, CRUSH, WEAR, NOISE, ECHO, ROOM. A value over 1 is more than the medium normally gives.
#pragma once
#include "TarnishDSP.h"
#include <vector>

namespace tar
{
enum Studio { LiveRoom, RockRoom, WoodRoom, Chamber, Chapel, Scoring };
struct Preset
{
    const char* cat; const char* name; int medium; float curve[kStages][2];
    int noise = NoiseOwn, drift = DriftNatural, echo = Slap, room = WoodRoom;
};

inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> list = {
        // the house preset: what TARNISH is for. A performance in a real room, onto a well-used cassette.
        { "NOISE DIVISION", "WORN TAPE, REAL ROOM", Cassette, { { .5f, .9f }, { .4f, .8f }, { .5f, .9f }, { 0, 0 }, { .3f, .7f }, { .35f, .7f }, { 0, 0 }, { .35f, .6f } }, NoiseOwn, DriftNatural, Slap, WoodRoom },

        { "CASSETTE", "WORN CASSETTE DEMO", Cassette, { { .6f, 1 }, { .6f, 1.1f }, { .6f, 1 }, { 0, 0 }, { .5f, 1 }, { .5f, .9f }, { 0, 0 }, { 0, 0 } } },
        { "CASSETTE", "FRESH CHROME TAPE", Cassette, { { .4f, .8f }, { .15f, .35f }, { .25f, .5f }, { 0, 0 }, { .05f, .2f }, { .2f, .4f }, { 0, 0 }, { 0, 0 } } },
        { "CASSETTE", "POCKET PLAYER, LOW BATTERY", Cassette, { { .5f, .9f }, { .9f, 1.5f }, { .6f, 1.1f }, { 0, 0 }, { .4f, .8f }, { .4f, .8f }, { 0, 0 }, { 0, 0 } }, NoiseOwn, DriftSlow },
        { "CASSETTE", "FOUR-TRACK BEDROOM", Cassette, { { .8f, 1.3f }, { .4f, .7f }, { .5f, .9f }, { 0, 0 }, { .3f, .6f }, { .5f, 1 }, { 0, 0 }, { .35f, .6f } }, NoiseOwn, DriftNatural, Slap, LiveRoom },
        { "CASSETTE", "LEFT IN A HOT CAR", Cassette, { { .5f, .8f }, { .8f, 1.4f }, { .8f, 1.3f }, { 0, 0 }, { .8f, 1.4f }, { .6f, 1.1f }, { 0, 0 }, { 0, 0 } }, NoiseOwn, DriftFast },

        { "REEL", "HALF-INCH MIX GLUE", Reel, { { .5f, 1 }, { .1f, .3f }, { .3f, .6f }, { 0, 0 }, { 0, .1f }, { .15f, .4f }, { 0, 0 }, { 0, 0 } } },
        { "REEL", "HOT TAPE DRUMS", Reel, { { .9f, 1.5f }, { .1f, .2f }, { .4f, .7f }, { 0, 0 }, { 0, .1f }, { .2f, .4f }, { 0, 0 }, { 0, 0 } } },
        { "REEL", "TAPE ECHO THROW", Reel, { { .5f, .9f }, { .4f, .8f }, { .4f, .7f }, { 0, 0 }, { .1f, .3f }, { .3f, .5f }, { .6f, 1.1f }, { 0, 0 } }, NoiseOwn, DriftNatural, EighthDot },
        { "REEL", "SLAP IN A CHAMBER", Reel, { { .5f, .8f }, { .2f, .4f }, { .3f, .6f }, { 0, 0 }, { 0, .1f }, { .2f, .4f }, { .5f, .8f }, { .4f, .7f } }, NoiseOwn, DriftNatural, Slap, Chamber },
        { "REEL", "OLD MASTER TAPE", Reel, { { .5f, .8f }, { .5f, 1 }, { .7f, 1.2f }, { 0, 0 }, { .6f, 1.2f }, { .6f, 1.1f }, { 0, 0 }, { 0, 0 } } },

        { "VINYL", "DUSTY 45", Vinyl, { { .4f, .7f }, { .4f, .8f }, { .5f, .9f }, { 0, 0 }, { .4f, .8f }, { .7f, 1.2f }, { 0, 0 }, { 0, 0 } }, NoiseOwn, DriftFast },
        { "VINYL", "CLEAN PRESSING", Vinyl, { { .25f, .5f }, { .15f, .3f }, { .3f, .5f }, { 0, 0 }, { .05f, .15f }, { .2f, .4f }, { 0, 0 }, { 0, 0 } } },
        { "VINYL", "SAMPLED FROM VINYL", Vinyl, { { .5f, .8f }, { .3f, .5f }, { .5f, .8f }, { .5f, .9f }, { .2f, .4f }, { .6f, 1 }, { 0, 0 }, { 0, 0 } } },
        { "VINYL", "WARPED RECORD", Vinyl, { { .3f, .6f }, { 1, 1.5f }, { .4f, .7f }, { 0, 0 }, { .3f, .6f }, { .5f, .9f }, { 0, 0 }, { 0, 0 } } },
        { "VINYL", "JUST THE CRACKLE", Vinyl, { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { .6f, 1.2f }, { 0, 0 }, { 0, 0 } } },

        { "VHS", "VHS RENTAL", Vhs, { { .5f, .9f }, { .6f, 1.1f }, { .6f, 1 }, { 0, .1f }, { .5f, .9f }, { .5f, .9f }, { 0, 0 }, { 0, 0 } } },
        { "VHS", "CAMCORDER MEMORIES", Vhs, { { .4f, .8f }, { .7f, 1.2f }, { .5f, .9f }, { 0, 0 }, { .4f, .8f }, { .5f, .9f }, { 0, 0 }, { .4f, .7f } }, NoiseOwn, DriftNatural, Slap, LiveRoom },
        { "VHS", "TRACKING ERROR", Vhs, { { .5f, .9f }, { .8f, 1.4f }, { .6f, 1 }, { 0, .2f }, { .9f, 1.5f }, { .6f, 1.1f }, { 0, 0 }, { 0, 0 } }, NoiseOwn, DriftFast },

        { "SAMPLER", "12-BIT DRUM BREAK", Sampler, { { .5f, .9f }, { 0, 0 }, { .4f, .7f }, { .7f, 1.1f }, { 0, 0 }, { .1f, .3f }, { 0, 0 }, { 0, 0 } } },
        { "SAMPLER", "8-BIT COMPUTER", Sampler, { { .4f, .7f }, { 0, 0 }, { .6f, 1 }, { 1, 1.5f }, { 0, 0 }, { .1f, .3f }, { 0, 0 }, { 0, 0 } } },
        { "SAMPLER", "EARLY DIGITAL KEYS", Sampler, { { .2f, .4f }, { 0, 0 }, { .3f, .5f }, { .4f, .7f }, { 0, 0 }, { .1f, .2f }, { 0, 0 }, { 0, 0 } } },
        { "SAMPLER", "RESAMPLED TO TAPE", Sampler, { { .5f, .9f }, { .3f, .6f }, { .4f, .7f }, { .6f, 1 }, { .1f, .3f }, { .3f, .6f }, { 0, 0 }, { 0, 0 } }, NoiseHiss },

        { "PHONE", "PHONE VOCAL", Phone, { { .5f, .9f }, { 0, 0 }, { .8f, 1 }, { .7f, 1 }, { .2f, .5f }, { .3f, .6f }, { 0, 0 }, { 0, 0 } } },
        { "PHONE", "BAD LINE", Phone, { { .6f, 1 }, { 0, 0 }, { .9f, 1.1f }, { .8f, 1.2f }, { .8f, 1.4f }, { .5f, 1 }, { 0, 0 }, { 0, 0 } }, NoiseStatic },
        { "PHONE", "VOICEMAIL FROM A STAIRWELL", Phone, { { .5f, .8f }, { 0, 0 }, { .8f, 1 }, { .7f, 1 }, { .2f, .5f }, { .3f, .6f }, { 0, 0 }, { .5f, .9f } }, NoiseOwn, DriftNatural, Slap, Chapel },

        { "BY SOURCE", "WOBBLY KEYS", Cassette, { { .2f, .4f }, { .7f, 1.3f }, { .3f, .6f }, { 0, 0 }, { .1f, .3f }, { .2f, .4f }, { 0, 0 }, { 0, 0 } } },
        { "BY SOURCE", "LO-FI DRUM BUS", Cassette, { { .8f, 1.4f }, { .2f, .4f }, { .5f, .8f }, { .3f, .6f }, { .1f, .3f }, { .3f, .6f }, { 0, 0 }, { .2f, .4f } }, NoiseOwn, DriftNatural, Slap, RockRoom },
        { "BY SOURCE", "MIX BUS, A TOUCH OF TAPE", Reel, { { .3f, .6f }, { .05f, .15f }, { .2f, .4f }, { 0, 0 }, { 0, 0 }, { .05f, .15f }, { 0, 0 }, { 0, 0 } } },
        { "BY SOURCE", "DREAMY GUITAR ECHO", Cassette, { { .4f, .7f }, { .5f, .9f }, { .5f, .8f }, { 0, 0 }, { .2f, .4f }, { .3f, .5f }, { .6f, 1 }, { .3f, .5f } }, NoiseOwn, DriftNatural, Quarter, Scoring },
        { "BY SOURCE", "BASS WITH TAPE WEIGHT", Reel, { { .7f, 1.2f }, { 0, .1f }, { .5f, .9f }, { 0, 0 }, { 0, 0 }, { .1f, .2f }, { 0, 0 }, { 0, 0 } } },

        { "ONE STAGE", "JUST THE HISS", Cassette, { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { .6f, 1.2f }, { 0, 0 }, { 0, 0 } }, NoiseHiss },
        { "ONE STAGE", "JUST THE WOBBLE", Cassette, { { 0, 0 }, { .7f, 1.4f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } } },
        { "ONE STAGE", "JUST THE ROOM", Reel, { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { .6f, 1.1f } }, NoiseOwn, DriftNatural, Slap, WoodRoom },
    };
    return list;
}
}
