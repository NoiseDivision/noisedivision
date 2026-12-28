#pragma once
// WAVER's presets: in sections by effect, the lightest first. A preset starts from every control's default and sets
// the ones it names (the guards stay as they are unless it names them; the second slot is off unless it names it, "b_" ids).
// Names describe the sound.
#include <initializer_list>
#include <utility>

namespace waver
{
struct Preset
{
    const char* section; const char* name;
    std::initializer_list<std::pair<const char*, float>> set;
};

// values as the controls show them: %, ms, Hz; choices by number (type: 0 CHORUS, 1 HYPER / DIM, 2 FLANGER, 3 PHASER, 4 TREM / PAN;
// div: 0 4 BARS, 1 2 BARS, 2 1 BAR, 3 1/2 BAR, 4 1/4., 5 1/4, 6 1/8., 7 1/4T, 8 1/8, 9 1/8T, 10 1/16; stages: 0 2 .. 11 24; styles: 4 CLASSIC, the default)
inline const Preset kPresets[] = {
    { "CHORUS", "INIT", { { "type", 0 } } },
    { "CHORUS", "SUBTLE WIDTH", { { "type", 0 }, { "chStyle", 3 }, { "voices", 2 }, { "depth", 18 }, { "width", 60 }, { "mix", 25 }, { "div", 2 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 }, { "toneHz", 12000 } } },
    { "CHORUS", "VOCAL DOUBLE", { { "type", 0 }, { "chStyle", 3 }, { "voices", 2 }, { "delay", 18 }, { "spread", 8 }, { "depth", 14 }, { "width", 70 }, { "mix", 30 }, { "div", 1 }, { "lfoShape", 0 }, { "toneHz", 12000 } } },
    { "CHORUS", "WIDE SUPERSAW", { { "type", 0 }, { "chStyle", 0 }, { "voices", 4 }, { "depth", 42 }, { "width", 80 }, { "mix", 35 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 }, { "toneHz", 12000 } } },
    { "CHORUS", "ANALOG WARMTH", { { "type", 0 }, { "chStyle", 2 }, { "voices", 2 }, { "depth", 35 }, { "width", 70 }, { "mix", 45 }, { "toneHz", 7000 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 } } },
    { "CHORUS", "TAPE WOBBLE", { { "type", 0 }, { "chStyle", 1 }, { "voices", 2 }, { "depth", 55 }, { "width", 50 }, { "mix", 45 }, { "div", 2 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 }, { "toneHz", 12000 } } },
    { "CHORUS", "LUSH ENSEMBLE", { { "type", 0 }, { "chStyle", 0 }, { "voices", 8 }, { "delay", 14 }, { "spread", 10 }, { "depth", 50 }, { "width", 100 }, { "mix", 50 }, { "chFeedback", 15 }, { "lfoShape", 0 }, { "toneHz", 12000 } } },

    { "HYPER / DIM", "DIMENSION ONLY", { { "type", 1 }, { "hyperOn", 0 }, { "size", 40 }, { "dimMix", 50 } } },
    { "HYPER / DIM", "GENTLE UNISON", { { "type", 1 }, { "unison", 3 }, { "depth", 20 }, { "hyperMix", 40 }, { "dimOn", 0 } } },
    { "HYPER / DIM", "THICK LEAD", { { "type", 1 }, { "unison", 7 }, { "depth", 35 }, { "hyperMix", 60 }, { "size", 55 }, { "dimMix", 40 } } },
    { "HYPER / DIM", "WIDE PAD", { { "type", 1 }, { "unison", 5 }, { "depth", 50 }, { "hyperMix", 70 }, { "size", 80 }, { "dimMix", 60 }, { "hyperWidth", 100 } } },

    { "FLANGER", "SOFT SWEEP", { { "type", 2 }, { "flStyle", 3 }, { "depth", 40 }, { "flFeedback", 30 }, { "mix", 40 }, { "div", 1 }, { "lfoShape", 0 }, { "flDelay", 2 }, { "toneHz", 12000 } } },
    { "FLANGER", "TAPE FLANGE", { { "type", 2 }, { "flStyle", 0 }, { "depth", 55 }, { "flFeedback", 40 }, { "mix", 60 }, { "flDelay", 3 }, { "div", 1 }, { "lfoShape", 0 }, { "toneHz", 12000 } } },
    { "FLANGER", "JET SWEEP", { { "type", 2 }, { "flStyle", 1 }, { "depth", 60 }, { "flFeedback", 70 }, { "mix", 50 }, { "div", 2 }, { "lfoShape", 0 }, { "flDelay", 2 }, { "toneHz", 12000 } } },
    { "FLANGER", "THROUGH-ZERO", { { "type", 2 }, { "flStyle", 2 }, { "depth", 80 }, { "flFeedback", 0 }, { "mix", 100 }, { "flDelay", 3 }, { "div", 1 }, { "lfoShape", 0 }, { "toneHz", 12000 } } },
    { "FLANGER", "METALLIC", { { "type", 2 }, { "flStyle", 1 }, { "depth", 35 }, { "flFeedback", -85 }, { "flDelay", 1 }, { "mix", 60 }, { "div", 3 }, { "lfoShape", 0 }, { "toneHz", 12000 } } },

    { "PHASER", "SMOOTH SWIRL", { { "type", 3 }, { "phStyle", 1 }, { "stages", 1 }, { "phFeedback", 20 }, { "depth", 50 }, { "mix", 45 }, { "div", 1 }, { "lfoShape", 0 }, { "phFreq", 800 } } },
    { "PHASER", "SLOW SPIN", { { "type", 3 }, { "phStyle", 0 }, { "stages", 2 }, { "phFreq", 800 }, { "phFeedback", 40 }, { "depth", 60 }, { "width", 50 }, { "mix", 50 }, { "div", 2 }, { "lfoShape", 0 } } },
    { "PHASER", "DEEP PHASE", { { "type", 3 }, { "phStyle", 2 }, { "stages", 3 }, { "phFeedback", 60 }, { "depth", 70 }, { "mix", 55 }, { "div", 2 }, { "lfoShape", 0 }, { "phFreq", 800 } } },
    { "PHASER", "SPIRAL", { { "type", 3 }, { "phStyle", 3 }, { "stages", 5 }, { "stageSpread", 50 }, { "depth", 60 }, { "mix", 60 }, { "div", 3 }, { "lfoShape", 0 }, { "phFreq", 800 }, { "phFeedback", 40 } } },

    { "TREM / PAN", "GENTLE PAN", { { "type", 4 }, { "tremMode", 1 }, { "depth", 50 }, { "width", 100 }, { "mix", 100 }, { "div", 2 } } },
    { "TREM / PAN", "PULSE 1/4", { { "type", 4 }, { "tremMode", 0 }, { "depth", 70 }, { "width", 0 }, { "mix", 100 }, { "div", 5 } } },
    { "TREM / PAN", "PAN 1/8", { { "type", 4 }, { "tremMode", 1 }, { "depth", 80 }, { "width", 100 }, { "mix", 100 }, { "div", 8 } } },
    { "TREM / PAN", "CHOP 1/16", { { "type", 4 }, { "tremMode", 0 }, { "tremShape", 2 }, { "smooth", 20 }, { "depth", 100 }, { "width", 0 }, { "mix", 100 }, { "div", 10 } } },
    { "TREM / PAN", "GATED PAD", { { "type", 4 }, { "tremMode", 2 }, { "tremShape", 2 }, { "smooth", 40 }, { "depth", 85 }, { "width", 80 }, { "mix", 100 }, { "div", 8 } } },
    { "TWO EFFECTS", "WIDE + SWIRL", { { "type", 0 }, { "chStyle", 0 }, { "voices", 4 }, { "depth", 40 }, { "width", 80 }, { "mix", 35 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 }, { "toneHz", 12000 },
                                       { "bOn", 1 }, { "b_type", 3 }, { "b_phStyle", 1 }, { "b_stages", 1 }, { "b_depth", 45 }, { "b_mix", 30 }, { "b_div", 1 }, { "b_lfoShape", 0 }, { "b_phFreq", 800 }, { "b_phFeedback", 40 } } },
    { "TWO EFFECTS", "THICK + SWEEP", { { "type", 1 }, { "unison", 5 }, { "depth", 30 }, { "hyperMix", 55 }, { "size", 50 }, { "dimMix", 35 },
                                        { "bOn", 1 }, { "b_type", 2 }, { "b_flStyle", 3 }, { "b_depth", 40 }, { "b_flFeedback", 40 }, { "b_mix", 35 }, { "b_div", 1 }, { "b_lfoShape", 0 }, { "b_flDelay", 2 }, { "b_toneHz", 12000 } } },
    { "TWO EFFECTS", "CHORUS + PAN", { { "type", 0 }, { "chStyle", 3 }, { "voices", 2 }, { "depth", 25 }, { "width", 70 }, { "mix", 30 }, { "lfoShape", 0 }, { "delay", 12 }, { "spread", 6 }, { "toneHz", 12000 },
                                       { "bOn", 1 }, { "b_type", 4 }, { "b_tremMode", 1 }, { "b_depth", 45 }, { "b_width", 100 }, { "b_mix", 100 }, { "b_div", 2 } } },
};
constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
} // namespace waver
