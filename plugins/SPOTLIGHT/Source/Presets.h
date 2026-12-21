// SPOTLIGHT factory presets. Names describe the sound; the chains they are modelled on are named in the manual only.
#pragma once
#include "SpotDSP.h"
#include <vector>
#include <algorithm>

namespace spot
{
struct Preset { const char* cat; const char* name; Voice v; };

// curves: { at 50, at 100 } for GATE, TUNE, DE-ESS, COMP, TONE, HEAT, WIDTH, SPACE
inline Voice make (std::initializer_list<std::array<float, 2>> c)
{
    Voice v; int i = 0; for (auto& a : c) { if (i < kStages) { v.curve[i][0] = a[0]; v.curve[i][1] = a[1]; } ++i; } return v;
}

inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> list = []
    {
        std::vector<Preset> p;
        auto add = [&] (const char* cat, const char* name, Voice v) { p.push_back ({ cat, name, v }); };
        Voice v;
        // ---- NOISE DIVISION: the house preset. Everything the plugin does best, each a little: a modern, open top (the air
        // shelf over the precise de-esser), fader riding into a fast and a slow compressor with a parallel layer, tape for the
        // analog touch, a light double, an eighth-note echo and a real room (AZIMOTH's wood room) instead of a reverb,
        // and a gentle, slow tune.
        v = make ({ { .25f, .45f }, { .2f, .35f }, { .5f, .85f }, { .5f, .9f }, { .55f, 1 }, { .25f, .5f }, { .2f, .4f }, { .3f, .55f } });
        v.c1 = Fet; v.c2 = Opto; v.hpf = 95; v.bodyHz = 190; v.bodyDb = 1; v.mudHz = 320; v.mudDb = -2.5f; v.presHz = 4200; v.presDb = 2; v.heat = Tape; v.heatDrive = .8f;
        v.reso = .8f; v.dblMs = 16; v.dblCents = 8; v.space = WoodRoomSp; v.revSend = .85f; v.dlySend = .3f; v.dlyTime = Eighth; v.dlyFb = .2f; v.tuneSpeed = 35;
        v.dlyStyle = 1; v.dlyAge = 1.0f; add ("NOISE DIVISION", "MODERN TAPE + REAL ROOM", v);
        // ---- POP
        v = make ({ { .25f, .5f }, { 0, 0 }, { .45f, .8f }, { .5f, .9f }, { .55f, 1 }, { .15f, .4f }, { 0, .15f }, { .25f, .5f } });
        v.c1 = Fet; v.c2 = Opto; v.hpf = 95; v.mudDb = -2.5f; v.presHz = 4500; v.presDb = 2; v.airHz = 11500; v.airDb = 5; v.heat = Tube; v.heatDrive = .6f; v.revSize = .9f; v.revPre = 35; v.revSend = .8f;
        add ("POP", "MODERN POP AIR", v);
        v = make ({ { .3f, .6f }, { .5f, .8f }, { .5f, .9f }, { .6f, 1 }, { .55f, 1 }, { .2f, .45f }, { .3f, .6f }, { .3f, .6f } });
        v.c1 = Fet; v.c2 = Vca; v.c2Depth = 1.2f; v.hpf = 100; v.presHz = 5000; v.presDb = 2.5f; v.airDb = 5.5f; v.heatDrive = .7f; v.dblMs = 15; v.dblCents = 9; v.revSize = 1; v.revSend = .7f; v.dlySend = .45f; v.dlyTime = Eighth; v.dlyFb = .28f; v.tuneSpeed = 18;
        v.dlyStyle = 5; v.dlyAge = 1.0f; add ("POP", "RADIO POLISH + TUNE", v);
        v = make ({ { .15f, .3f }, { 0, 0 }, { .35f, .7f }, { .4f, .75f }, { .5f, .9f }, { .1f, .25f }, { 0, 0 }, { .45f, .9f } });
        v.c1 = Opto; v.c2 = Mu; v.c1Depth = .9f; v.hpf = 80; v.bodyHz = 200; v.bodyDb = 1.5f; v.mudDb = -1.5f; v.presHz = 3500; v.presDb = 1.5f; v.airHz = 12000; v.airDb = 4; v.heat = Tape; v.heatDrive = .5f; v.space = HallSp; v.revSize = .9f; v.revSend = 1.6f;
        v.space = ChapelSp;
        add ("POP", "INTIMATE BALLAD", v);
        v = make ({ { .3f, .55f }, { 0, 0 }, { .5f, .9f }, { .65f, 1.1f }, { .6f, 1 }, { .25f, .55f }, { .45f, .8f }, { .25f, .45f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.1f; v.c2Depth = .8f; v.hpf = 110; v.presHz = 4200; v.presDb = 3; v.airDb = 4.5f; v.heat = Tube; v.heatDrive = .9f; v.dblMs = 18; v.dblCents = 11; v.revSize = .8f; v.revSend = .6f; v.dlySend = .4f; v.dlyTime = Slap;
        v.dlyStyle = 4; v.dlyAge = 1.0f; add ("POP", "WIDE CHORUS STACK", v);
        // ---- RAP
        v = make ({ { .35f, .65f }, { 0, 0 }, { .4f, .75f }, { .65f, 1.1f }, { .55f, 1 }, { .25f, .55f }, { 0, 0 }, { .12f, .25f } });
        v.c1 = Fet; v.c2 = Vca; v.c1Depth = 1.2f; v.hpf = 85; v.bodyHz = 160; v.bodyDb = 1.5f; v.mudHz = 350; v.mudDb = -3; v.presHz = 3800; v.presDb = 3; v.airHz = 10000; v.airDb = 3; v.heat = Grit; v.heatDrive = .6f; v.space = RoomSp; v.revSend = 1.2f; v.dlySend = .3f;
        v.space = LiveRoomSp;
        v.dlyStyle = 1; v.dlyAge = 0.8f; add ("RAP", "UPFRONT RAP", v);
        v = make ({ { .4f, .7f }, { 0, 0 }, { .35f, .65f }, { .75f, 1.25f }, { .5f, .9f }, { .4f, .8f }, { 0, 0 }, { .1f, .2f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.3f; v.c2Depth = 1.1f; v.hpf = 90; v.bodyHz = 150; v.bodyDb = 2; v.mudDb = -2.5f; v.presHz = 3000; v.presDb = 3.5f; v.airDb = 2; v.heat = Grit; v.heatDrive = .75f; v.space = RoomSp; v.revSend = 1;
        v.space = LiveRoomSp;
        add ("RAP", "HARD AND DRY", v);
        v = make ({ { .3f, .6f }, { 0, 0 }, { .4f, .7f }, { .5f, .9f }, { .5f, .9f }, { .3f, .6f }, { 0, .2f }, { .2f, .4f } });
        v.c1 = Opto; v.c2 = Vca; v.hpf = 80; v.bodyHz = 180; v.bodyDb = 2.5f; v.mudDb = -2; v.presHz = 3200; v.presDb = 2; v.airHz = 9000; v.airDb = 1.5f; v.heat = Tape; v.heatDrive = 1; v.space = PlateSp; v.revSize = .7f; v.revSend = .6f; v.dlySend = .5f; v.dlyTime = Quarter; v.dlyFb = .2f;
        v.dlyStyle = 2; v.dlyAge = 0.7f; add ("RAP", "WARM BOOM BAP", v);
        // ---- TRAP
        v = make ({ { .3f, .6f }, { .7f, 1 }, { .5f, .9f }, { .6f, 1 }, { .55f, 1 }, { .2f, .45f }, { .25f, .5f }, { .35f, .7f } });
        v.c1 = Fet; v.c2 = Vca; v.c2Depth = 1.2f; v.hpf = 110; v.mudDb = -3; v.presHz = 5000; v.presDb = 2.5f; v.airHz = 12000; v.airDb = 6; v.heatDrive = .6f; v.dblCents = 10; v.space = HallSp; v.revSize = .8f; v.revSend = .8f; v.dlySend = .6f; v.dlyTime = EighthDot; v.dlyFb = .35f; v.tuneSpeed = 4;
        v.dlyStyle = 5; v.dlyAge = 1.0f; add ("TRAP", "HARD TUNE MELODIC", v);
        v = make ({ { .25f, .5f }, { .5f, .85f }, { .45f, .8f }, { .5f, .9f }, { .5f, .95f }, { .15f, .3f }, { .4f, .75f }, { .45f, .9f } });
        v.c1 = Opto; v.c2 = Vca; v.hpf = 120; v.mudDb = -3; v.presDb = 1.5f; v.airHz = 12500; v.airDb = 6; v.heat = Tape; v.heatDrive = .5f; v.dblMs = 20; v.dblCents = 12; v.space = HallSp; v.revSize = 1.2f; v.revSend = 1; v.dlySend = .7f; v.dlyTime = Quarter; v.dlyFb = .4f; v.tuneSpeed = 12;
        v.dlyStyle = 7; v.dlyAge = 1.0f; add ("TRAP", "CLOUD AND HAZE", v);
        v = make ({ { .35f, .65f }, { .4f, .7f }, { .4f, .75f }, { .7f, 1.15f }, { .5f, .9f }, { .3f, .6f }, { .5f, .9f }, { .15f, .3f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.2f; v.hpf = 100; v.presHz = 3500; v.presDb = 3; v.airDb = 3.5f; v.heat = Grit; v.heatDrive = .7f; v.dblMs = 13; v.dblCents = 7; v.space = RoomSp; v.revSend = .7f; v.dlySend = .4f; v.dlyTime = Sixteenth; v.dlyFb = .15f; v.tuneSpeed = 10;
        v.dlyStyle = 6; v.dlyAge = 1.0f; add ("TRAP", "AD-LIB THROW", v);
        // ---- R&B
        v = make ({ { .2f, .4f }, { .3f, .55f }, { .45f, .8f }, { .5f, .85f }, { .5f, .95f }, { .15f, .35f }, { .35f, .7f }, { .35f, .7f } });
        v.c1 = Opto; v.c2 = Mu; v.c1Depth = 1.1f; v.hpf = 85; v.bodyHz = 220; v.bodyDb = 1; v.mudDb = -2; v.presHz = 4000; v.presDb = 1.5f; v.airHz = 12000; v.airDb = 5; v.heat = Tube; v.heatDrive = .5f; v.dblMs = 17; v.dblCents = 9; v.revSize = 1.15f; v.revPre = 45; v.revSend = 1; v.tuneSpeed = 35;
        add ("R&B", "SILK PLATE + DOUBLE", v);
        v = make ({ { .2f, .4f }, { 0, 0 }, { .4f, .75f }, { .45f, .8f }, { .5f, .9f }, { .3f, .6f }, { 0, .2f }, { .3f, .6f } });
        v.c1 = Mu; v.c2 = Opto; v.hpf = 75; v.bodyHz = 200; v.bodyDb = 2.5f; v.mudDb = -1.5f; v.presHz = 3000; v.presDb = 1.5f; v.airHz = 10000; v.airDb = 2; v.heat = Tape; v.heatDrive = 1; v.revSize = 1; v.revSend = .9f; v.dlySend = .3f;
        v.space = ChamberSp;
        v.dlyStyle = 1; v.dlyAge = 1.3f; add ("R&B", "VINTAGE SOUL", v);
        v = make ({ { .25f, .45f }, { .35f, .6f }, { .5f, .9f }, { .55f, .95f }, { .55f, 1 }, { .1f, .25f }, { .3f, .55f }, { .3f, .55f } });
        v.c1 = Fet; v.c2 = Opto; v.hpf = 100; v.mudDb = -3; v.presHz = 5500; v.presDb = 2; v.airHz = 13000; v.airDb = 6; v.heatDrive = .4f; v.dblCents = 8; v.revSize = .85f; v.revSend = .7f; v.dlySend = .5f; v.dlyTime = Eighth; v.dlyFb = .3f; v.tuneSpeed = 28;
        v.dlyStyle = 0; v.dlyAge = 1.0f; add ("R&B", "GLASS TOP LINE", v);
        // ---- ROCK
        v = make ({ { .3f, .55f }, { 0, 0 }, { .35f, .65f }, { .65f, 1.1f }, { .5f, .9f }, { .45f, .9f }, { 0, .2f }, { .2f, .4f } });
        v.c1 = Fet; v.c2 = Opto; v.c1Depth = 1.2f; v.c2Depth = 1; v.hpf = 100; v.bodyDb = 1; v.mudHz = 400; v.mudDb = -2.5f; v.presHz = 3000; v.presDb = 3.5f; v.airHz = 9000; v.airDb = 2.5f; v.heat = Tube; v.heatDrive = 1.2f; v.space = PlateSp; v.revSize = .8f; v.revSend = .7f; v.dlySend = .5f; v.dlyTime = Slap;
        v.space = RockRoomSp;
        v.dlyStyle = 1; v.dlyAge = 1.0f; add ("ROCK", "FAST FET > SLOW OPTO", v);
        v = make ({ { .3f, .5f }, { 0, 0 }, { .3f, .55f }, { .75f, 1.25f }, { .45f, .85f }, { .6f, 1.2f }, { 0, 0 }, { .18f, .36f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.3f; v.c2Depth = 1.2f; v.hpf = 120; v.mudHz = 380; v.mudDb = -3; v.presHz = 2800; v.presDb = 4; v.airDb = 1.5f; v.heat = Grit; v.heatDrive = .95f; v.space = RoomSp; v.revSend = 1.4f; v.dlySend = .6f; v.dlyTime = Slap;
        v.space = WoodRoomSp;
        v.dlyStyle = 2; v.dlyAge = 1.0f; add ("ROCK", "GARAGE SCREAM", v);
        v = make ({ { .2f, .4f }, { 0, 0 }, { .35f, .65f }, { .5f, .9f }, { .5f, .9f }, { .3f, .6f }, { 0, 0 }, { .4f, .8f } });
        v.c1 = Opto; v.c2 = Mu; v.hpf = 90; v.bodyDb = 1.5f; v.presHz = 3500; v.presDb = 2; v.airHz = 10000; v.airDb = 3; v.heat = Tape; v.heatDrive = .9f; v.space = PlateSp; v.revSize = 1.3f; v.revPre = 60; v.revSend = 1; v.dlySend = .7f; v.dlyTime = Slap;
        v.dlyStyle = 1; v.dlyAge = 1.0f; add ("ROCK", "SLAP AND PLATE", v);
        // ---- INDIE
        v = make ({ { .15f, .3f }, { 0, 0 }, { .3f, .6f }, { .4f, .75f }, { .45f, .85f }, { .35f, .7f }, { .4f, .8f }, { .45f, .9f } });
        v.c1 = Mu; v.c2 = Opto; v.hpf = 110; v.bodyDb = 0; v.mudDb = -2; v.presHz = 3000; v.presDb = 1; v.airHz = 9000; v.airDb = 1; v.heat = Tape; v.heatDrive = 1.1f; v.dblMs = 22; v.dblCents = 13; v.space = HallSp; v.revSize = 1.3f; v.revSend = 1; v.dlySend = .5f; v.dlyTime = EighthDot; v.dlyFb = .35f;
        v.space = ChapelSp;
        v.dlyStyle = 7; v.dlyAge = 1.0f; add ("INDIE", "DREAM WASH", v);
        v = make ({ { .2f, .35f }, { 0, 0 }, { .3f, .6f }, { .45f, .8f }, { .5f, .9f }, { .2f, .4f }, { 0, 0 }, { .25f, .5f } });
        v.c1 = Opto; v.c2 = Mu; v.c1Depth = .9f; v.hpf = 85; v.bodyHz = 210; v.bodyDb = 1.5f; v.mudDb = -1.5f; v.presHz = 4000; v.presDb = 1.5f; v.airHz = 11000; v.airDb = 3.5f; v.heat = Tube; v.heatDrive = .6f; v.space = RoomSp; v.revSize = 1.2f; v.revSend = 1.3f;
        v.space = LiveRoomSp;
        add ("INDIE", "CLOSE FOLK", v);
        // ---- SPOKEN
        v = make ({ { .4f, .75f }, { 0, 0 }, { .45f, .8f }, { .55f, .95f }, { .5f, .9f }, { .1f, .2f }, { 0, 0 }, { 0, 0 } });
        v.c1 = Vca; v.c2 = Opto; v.c1Depth = 1; v.c2Depth = 1.2f; v.hpf = 80; v.bodyHz = 160; v.bodyDb = 2; v.mudHz = 300; v.mudDb = -3; v.presHz = 4000; v.presDb = 2; v.airHz = 10000; v.airDb = 2.5f; v.heat = Tube; v.heatDrive = .4f; v.revSend = 0;
        add ("SPOKEN", "BROADCAST VOICE", v);
        v = make ({ { .35f, .65f }, { 0, 0 }, { .4f, .75f }, { .45f, .8f }, { .45f, .85f }, { .05f, .15f }, { 0, 0 }, { .05f, .12f } });
        v.c1 = Opto; v.c2 = Vca; v.hpf = 75; v.bodyDb = 1; v.mudDb = -2; v.presHz = 3500; v.presDb = 1.5f; v.airDb = 2; v.heat = Tape; v.heatDrive = .4f; v.space = RoomSp; v.revSize = .8f; v.revSend = .9f;
        v.space = LiveRoomSp;
        add ("SPOKEN", "NATURAL PODCAST", v);

        // ================= added in 0.6.0 (they are sorted into their groups at the end) =================
        auto set = [&] (float airHz, float airDb, float airAtten, float ride, float parallel, float reso) { v.airHz = airHz; v.airDb = airDb; v.airAtten = airAtten; v.ride = ride; v.parallel = parallel; v.reso = reso; };
        // ---- BACKING: everything that is not the lead
        v = make ({ { .3f, .55f }, { 0, 0 }, { .55f, .95f }, { .7f, 1.2f }, { .5f, .9f }, { .1f, .2f }, { .45f, .85f }, { .3f, .55f } });
        v.c1 = Fet; v.c2 = Vca; v.c1Depth = 1.1f; v.c2Depth = 1.3f; v.hpf = 140; v.mudHz = 300; v.mudDb = -3; v.presHz = 3500; v.presDb = -1.5f; v.heat = Tape; v.heatDrive = .5f; v.dblMs = 19; v.dblCents = 12; v.revSize = .9f; v.revSend = .8f;
        set (12000, 1.5f, 0, 1, .6f, .6f); add ("BACKING", "TUCKED BACKING STACK", v);
        v = make ({ { .25f, .45f }, { 0, 0 }, { .6f, 1 }, { .5f, .9f }, { .5f, .9f }, { .1f, .2f }, { .4f, .75f }, { .45f, .85f } });
        v.c1 = Opto; v.c2 = Vca; v.hpf = 160; v.mudDb = -3; v.presHz = 3000; v.presDb = -2; v.heat = Tape; v.heatDrive = .4f; v.dblMs = 21; v.dblCents = 12; v.space = HallSp; v.revSend = 1;
        set (14000, 2, 0, .9f, .3f, .6f); add ("BACKING", "HARMONY BED", v);
        v = make ({ { .3f, .5f }, { 0, 0 }, { .6f, 1 }, { .7f, 1.2f }, { .5f, .9f }, { 0, .1f }, { .6f, 1.1f }, { .1f, .2f } });
        v.c1 = Fet; v.c2 = Vca; v.c1Depth = 1.2f; v.c2Depth = 1.2f; v.hpf = 220; v.bodyHz = 250; v.bodyDb = -2; v.mudDb = -3; v.presHz = 5000; v.presDb = 1; v.dblMs = 14; v.dblCents = 10; v.space = RoomSp; v.revSend = .6f;
        set (12000, 2, 0, 1, .4f, .6f); add ("BACKING", "THIN, WIDE DOUBLE", v);
        v = make ({ { .35f, .6f }, { 0, 0 }, { .5f, .9f }, { .7f, 1.15f }, { .5f, .9f }, { .2f, .4f }, { .3f, .6f }, { .55f, 1 } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.1f; v.hpf = 180; v.mudDb = -3; v.presHz = 4500; v.presDb = 2; v.heat = Grit; v.heatDrive = .5f; v.space = HallSp; v.revSize = 1.2f; v.revSend = 1; v.dlySend = .8f; v.dlyTime = Quarter; v.dlyFb = .45f;
        set (12000, 4, 0, .8f, .5f, .6f); v.dlyStyle = 3; v.dlyAge = 1.0f; add ("BACKING", "FAR-BACK AD-LIB", v);
        v = make ({ { .3f, .5f }, { 0, 0 }, { .3f, .55f }, { .8f, 1.3f }, { .45f, .85f }, { .4f, .8f }, { .3f, .6f }, { .25f, .45f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.3f; v.c2Depth = 1.2f; v.hpf = 130; v.mudHz = 400; v.mudDb = -2.5f; v.presHz = 2800; v.presDb = 3; v.heat = Grit; v.heatDrive = .8f; v.space = RockRoomSp; v.revSend = 1;
        set (10000, 2, 1.5f, .6f, 1, .5f); add ("BACKING", "GANG SHOUT", v);
        // ---- more genres
        v = make ({ { .45f, .8f }, { .6f, .95f }, { .55f, .95f }, { .65f, 1.1f }, { .55f, 1 }, { .15f, .3f }, { .3f, .55f }, { .3f, .55f } });
        v.c1 = Fet; v.c2 = Vca; v.c2Depth = 1.2f; v.hpf = 130; v.mudDb = -3; v.presHz = 5000; v.presDb = 2.5f; v.heatDrive = .5f; v.dblMs = 15; v.dblCents = 9; v.revSize = .7f; v.revPre = 25; v.revSend = .8f; v.dlySend = .5f; v.dlyTime = Eighth; v.dlyFb = .3f; v.tuneSpeed = 8;
        set (12000, 6, 0, .9f, .7f, .6f); v.dlyStyle = 5; v.dlyAge = 1.0f; add ("POP", "TIGHT DANCE TOPLINE", v);
        v = make ({ { .25f, .45f }, { .45f, .75f }, { .45f, .8f }, { .5f, .9f }, { .5f, .95f }, { .25f, .5f }, { .25f, .45f }, { .25f, .45f } });
        v.c1 = Opto; v.c2 = Vca; v.hpf = 100; v.bodyHz = 180; v.bodyDb = 1.5f; v.mudDb = -2; v.presHz = 4000; v.presDb = 2; v.heat = Tape; v.heatDrive = .8f; v.dblMs = 16; v.dblCents = 8; v.revSize = .8f; v.revSend = .7f; v.dlySend = .45f; v.dlyTime = Eighth; v.dlyFb = .25f; v.tuneSpeed = 20;
        set (12000, 4.5f, 0, .8f, .5f, .6f); v.dlyStyle = 3; v.dlyAge = 0.8f; add ("POP", "AFRO + DANCEHALL TUNE", v);
        v = make ({ { .4f, .7f }, { 0, 0 }, { .4f, .7f }, { .75f, 1.2f }, { .5f, .9f }, { .3f, .6f }, { 0, 0 }, { .08f, .16f } });
        v.c1 = Fet; v.c2 = Vca; v.c1Depth = 1.2f; v.c2Depth = 1.1f; v.hpf = 80; v.bodyHz = 140; v.bodyDb = 2.5f; v.mudHz = 300; v.mudDb = -2.5f; v.presHz = 2500; v.presDb = 2; v.heat = Tape; v.heatDrive = .8f; v.space = LiveRoomSp; v.revSend = 1.2f;
        set (14000, 2, 0, .9f, .9f, .6f); add ("RAP", "DARK, CLOSE DRILL", v);
        v = make ({ { .4f, .7f }, { 0, 0 }, { .4f, .7f }, { .75f, 1.25f }, { .55f, 1 }, { .45f, .85f }, { 0, .15f }, { .1f, .2f } });
        v.c1 = Fet; v.c2 = Fet; v.c1Depth = 1.3f; v.c2Depth = 1.2f; v.hpf = 150; v.mudHz = 350; v.mudDb = -3.5f; v.presHz = 3000; v.presDb = 4.5f; v.heat = Grit; v.heatDrive = .9f; v.space = RoomSp; v.revSend = .5f;
        set (10000, 3, 2, .7f, 1, .6f); add ("ROCK", "METAL, CUT THROUGH", v);
        v = make ({ { .15f, .3f }, { 0, 0 }, { .3f, .5f }, { .45f, .8f }, { .5f, .9f }, { .5f, .95f }, { .15f, .3f }, { .35f, .65f } });
        v.c1 = Mu; v.c2 = Opto; v.c1Depth = .9f; v.hpf = 150; v.bodyHz = 250; v.bodyDb = 2; v.mudDb = 0; v.presHz = 2000; v.presDb = 1.5f; v.heat = Tape; v.heatDrive = 1.3f; v.dblMs = 20; v.dblCents = 14; v.space = LiveRoomSp; v.revSend = 1;
        set (9000, -4, 0, .5f, 0, .3f); add ("INDIE", "LO-FI, WARM AND SMALL", v);
        v = make ({ { .2f, .35f }, { 0, 0 }, { .45f, .8f }, { .4f, .75f }, { .5f, .9f }, { .1f, .25f }, { 0, 0 }, { .25f, .45f } });
        v.c1 = Opto; v.c2 = Vca; v.c1Depth = .9f; v.c2Depth = .9f; v.hpf = 90; v.bodyHz = 200; v.bodyDb = 1; v.mudDb = -2; v.presHz = 3500; v.presDb = 3; v.heatDrive = .4f; v.revSize = .8f; v.revPre = 30; v.revSend = 1.2f; v.dlySend = .3f; v.dlyTime = Slap;
        set (12000, 3.5f, 0, .7f, .2f, .6f); v.dlyStyle = 1; v.dlyAge = 0.7f; add ("ROOTS", "CLEAR, FORWARD COUNTRY", v);
        v = make ({ { .15f, .25f }, { 0, 0 }, { .4f, .7f }, { .35f, .6f }, { .5f, .9f }, { .15f, .3f }, { 0, .15f }, { .4f, .75f } });
        v.c1 = Opto; v.c2 = Mu; v.c1Depth = .8f; v.c2Depth = .8f; v.hpf = 85; v.bodyHz = 200; v.bodyDb = 1.5f; v.mudDb = -1.5f; v.presHz = 3500; v.presDb = 2; v.heatDrive = .5f; v.space = ChapelSp; v.revSend = 1.1f;
        set (14000, 4, 0, .5f, .2f, .6f); add ("ROOTS", "BIG OPEN GOSPEL LEAD", v);
        v = make ({ { .1f, .2f }, { 0, 0 }, { .3f, .5f }, { .25f, .45f }, { .4f, .7f }, { .15f, .3f }, { 0, 0 }, { .33f, .6f } });
        v.c1 = Mu; v.c2 = Opto; v.c1Depth = .7f; v.c2Depth = .7f; v.hpf = 70; v.bodyHz = 180; v.bodyDb = 1; v.mudDb = -1; v.presHz = 3000; v.presDb = 1; v.heat = Tape; v.heatDrive = .5f; v.space = WoodRoomSp; v.revSend = 1.3f;
        set (14000, 2.5f, 0, .3f, 0, .5f); add ("ROOTS", "NATURAL CLOSE JAZZ", v);
        // ---- STUDIO ROOMS: built around a room from AZIMOTH
        v = make ({ { .15f, .3f }, { 0, 0 }, { .4f, .75f }, { .4f, .7f }, { .5f, .9f }, { .1f, .25f }, { 0, .1f }, { .45f, .85f } });
        v.c1 = Opto; v.c2 = Mu; v.c1Depth = .9f; v.c2Depth = .9f; v.hpf = 80; v.bodyHz = 200; v.bodyDb = 1.5f; v.mudDb = -1.5f; v.presHz = 3800; v.presDb = 1.5f; v.heat = Tape; v.heatDrive = .5f; v.space = ScoringSp; v.revSend = 1.3f;
        set (14000, 4.5f, 0, .6f, .1f, .6f); add ("STUDIO ROOMS", "SCORING STAGE BALLAD", v);
        v = make ({ { .2f, .35f }, { 0, 0 }, { .4f, .7f }, { .5f, .85f }, { .5f, .9f }, { .3f, .6f }, { 0, .2f }, { .45f, .85f } });
        v.c1 = Mu; v.c2 = Opto; v.hpf = 90; v.bodyHz = 200; v.bodyDb = 2; v.mudDb = -1.5f; v.presHz = 3000; v.presDb = 2; v.heat = Tape; v.heatDrive = 1; v.space = ChamberSp; v.revSend = 1; v.dlySend = .6f; v.dlyTime = Slap;
        set (10000, 3, 0, .6f, .2f, .6f); v.dlyStyle = 1; v.dlyAge = 1.4f; add ("STUDIO ROOMS", "CHAMBER ECHO VINTAGE POP", v);
        v = make ({ { .1f, .2f }, { 0, 0 }, { .35f, .6f }, { .4f, .7f }, { .45f, .85f }, { .25f, .5f }, { 0, 0 }, { .5f, .95f } });
        v.c1 = Fet; v.c2 = Opto; v.c1Depth = .9f; v.c2Depth = .9f; v.hpf = 95; v.mudHz = 380; v.mudDb = -2; v.presHz = 3000; v.presDb = 2.5f; v.heatDrive = .9f; v.space = RockRoomSp; v.revSend = 1.6f;
        set (10000, 3, 0, .5f, .3f, .6f); add ("STUDIO ROOMS", "LIVE IN THE ROOM", v);
        // ---- more speech
        v = make ({ { .45f, .8f }, { 0, 0 }, { .5f, .85f }, { .5f, .85f }, { .5f, .9f }, { .05f, .15f }, { 0, 0 }, { 0, 0 } });
        v.c1 = Opto; v.c2 = Vca; v.c2Depth = 1.1f; v.hpf = 75; v.bodyHz = 150; v.bodyDb = 2; v.mudHz = 280; v.mudDb = -2.5f; v.presHz = 3500; v.presDb = 1.5f; v.heat = Tape; v.heatDrive = .4f; v.revSend = 0;
        set (12000, 2.5f, 0, 1, .3f, .7f); add ("SPOKEN", "EVEN, WARM AUDIOBOOK", v);
        v = make ({ { .55f, .95f }, { 0, 0 }, { .5f, .85f }, { .7f, 1.15f }, { .55f, 1 }, { .1f, .2f }, { 0, 0 }, { 0, 0 } });
        v.c1 = Fet; v.c2 = Vca; v.c1Depth = 1.1f; v.c2Depth = 1.3f; v.hpf = 90; v.bodyHz = 160; v.bodyDb = 2; v.mudDb = -3; v.presHz = 4000; v.presDb = 3; v.heatDrive = .4f; v.revSend = 0;
        set (12000, 3, 0, 1, .8f, .7f); add ("SPOKEN", "LOUD, CLEAR STREAM VOICE", v);
        v = make ({ { .4f, .7f }, { 0, 0 }, { .55f, .95f }, { .6f, 1 }, { .5f, .95f }, { .1f, .2f }, { 0, 0 }, { 0, 0 } });
        v.c1 = Vca; v.c2 = Opto; v.c1Depth = 1.1f; v.c2Depth = 1.1f; v.hpf = 80; v.bodyHz = 140; v.bodyDb = 2.5f; v.mudHz = 300; v.mudDb = -3; v.presHz = 3800; v.presDb = 2.5f; v.heatDrive = .5f; v.revSend = 0;
        set (12000, 3, 0, .9f, .9f, .7f); add ("SPOKEN", "UP-FRONT VOICEOVER", v);
        // ---- UTILITY: one job, not a sound
        v = make ({ { .4f, .75f }, { 0, 0 }, { .5f, .9f }, { 0, 0 }, { .5f, 1 }, { 0, 0 }, { 0, 0 }, { 0, 0 } });
        v.hpf = 90; v.bodyDb = 0; v.mudDb = 0; v.presDb = 0; v.revSend = 0;
        set (12000, 0, 0, 0, 0, .9f); add ("UTILITY", "CLEAN-UP ONLY", v);
        v = make ({ { .2f, .35f }, { 0, 0 }, { .35f, .6f }, { .4f, .7f }, { .45f, .8f }, { .1f, .2f }, { 0, 0 }, { .3f, .5f } });
        v.c1 = Opto; v.c2 = Vca; v.c1Depth = .9f; v.c2Depth = .8f; v.hpf = 90; v.mudDb = -2; v.presHz = 4000; v.presDb = 1.5f; v.heatDrive = .4f; v.revSize = .8f; v.revSend = .8f;
        set (12000, 3, 0, .5f, 0, .5f); add ("UTILITY", "TRACKING (USE WITH LIVE)", v);
        v = make ({ { 0, 0 }, { .6f, 1 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } });
        v.tuneSpeed = 45; v.revSend = 0; set (12000, 0, 0, 0, 0, 0); add ("UTILITY", "TUNE ONLY, NATURAL", v);
        v = make ({ { 0, 0 }, { 1, 1 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } });
        v.tuneSpeed = 2; v.revSend = 0; set (12000, 0, 0, 0, 0, 0); add ("UTILITY", "TUNE ONLY, HARD", v);

        // The air on top (ALLOY's AIR band): every preset has some. { name, shelf frequency, boost at full, wide cut below it }
        struct Air { const char* name; float hz, db, atten; };
        static const Air air[] = {
            { "MODERN TAPE + REAL ROOM", 12000, 5, .5f },
            { "MODERN POP AIR", 12000, 5, 0 },     { "RADIO POLISH + TUNE", 12000, 5.5f, 0 }, { "INTIMATE BALLAD", 12000, 4, 0 },     { "WIDE CHORUS STACK", 12000, 4.5f, 0 },
            { "UPFRONT RAP", 10000, 3.5f, 1.5f },  { "HARD AND DRY", 10000, 3, 1.5f },        { "WARM BOOM BAP", 14000, 3.5f, 0 },
            { "HARD TUNE MELODIC", 12000, 6, 0 },  { "CLOUD AND HAZE", 12000, 6, 0 },         { "AD-LIB THROW", 10000, 3.5f, 1 },
            { "SILK PLATE + DOUBLE", 12000, 5, 0 },{ "VINTAGE SOUL", 14000, 3.5f, 0 },           { "GLASS TOP LINE", 12000, 6.5f, 0 },
            { "FAST FET > SLOW OPTO", 10000, 3, 1.5f }, { "GARAGE SCREAM", 10000, 3, 2 },     { "SLAP AND PLATE", 10000, 3, 0 },
            { "DREAM WASH", 14000, 3.5f, 0 },         { "CLOSE FOLK", 12000, 3.5f, 0 },          { "BROADCAST VOICE", 10000, 2.5f, 0 },  { "NATURAL PODCAST", 12000, 2.5f, 0 } };
        for (auto& pr : p) for (auto& a : air) if (juce::String (pr.name) == a.name) { pr.v.airHz = a.hz; pr.v.airDb = a.db; pr.v.airAtten = a.atten; }
        // Level riding before the compressors, and parallel compression under the voice. { name, ride, parallel }
        struct Dyn { const char* name; float ride, parallel; };
        static const Dyn dyn[] = {
            { "MODERN TAPE + REAL ROOM", .8f, .5f },
            { "MODERN POP AIR", .8f, .5f },   { "RADIO POLISH + TUNE", .9f, .8f }, { "INTIMATE BALLAD", .6f, 0 },   { "WIDE CHORUS STACK", .8f, .7f },
            { "UPFRONT RAP", .9f, .9f },      { "HARD AND DRY", .8f, 1 },          { "WARM BOOM BAP", .7f, .4f },
            { "HARD TUNE MELODIC", .9f, .6f },{ "CLOUD AND HAZE", .7f, .3f },      { "AD-LIB THROW", .7f, .6f },
            { "SILK PLATE + DOUBLE", .7f, .3f },{ "VINTAGE SOUL", .5f, 0 },        { "GLASS TOP LINE", .8f, .5f },
            { "FAST FET > SLOW OPTO", .6f, .5f },{ "GARAGE SCREAM", .5f, .8f },    { "SLAP AND PLATE", .5f, 0 },
            { "DREAM WASH", .5f, 0 },         { "CLOSE FOLK", .6f, 0 },            { "BROADCAST VOICE", 1, .7f },   { "NATURAL PODCAST", 1, .3f } };
        for (auto& pr : p) for (auto& d : dyn) if (juce::String (pr.name) == d.name) { pr.v.ride = d.ride; pr.v.parallel = d.parallel; }
        // the groups, in the order of the list
        static const char* order[] = { "NOISE DIVISION", "POP", "RAP", "TRAP", "R&B", "ROCK", "INDIE", "ROOTS", "STUDIO ROOMS", "BACKING", "SPOKEN", "UTILITY" };
        auto rank = [] (const Preset& x) { for (int i = 0; i < 12; ++i) if (juce::String (x.cat) == order[i]) return i; return 99; };
        std::stable_sort (p.begin(), p.end(), [&] (const Preset& x, const Preset& y) { return rank (x) < rank (y); });
        return p;
    }();
    return list;
}
}
