#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>

// Factory presets (built in) plus your own, saved as small XML files in
//   Windows: %APPDATA%\Noise Division\ALLOY\Presets
//   macOS:   ~/Library/Application Support/Noise Division/ALLOY/Presets
// The current preset's name is kept in the plugin state, so it comes back with the project.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    static juce::File getUserDir()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("ALLOY_PRESET_DIR", {});
        if (env.isNotEmpty()) return juce::File (env);
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("Noise Division").getChildFile ("ALLOY").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames() { juce::StringArray n; for (const auto& f : factory()) n.add (f.name); return n; }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.alpreset"))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }
    static juce::StringArray getAllNames() { auto a = getFactoryNames(); a.addArray (getUserNames()); return a; }
    static bool isFactory (const juce::String& name) { return getFactoryNames().contains (name); }
    static juce::String getDescription (const juce::String& name)
    {
        for (const auto& f : factory()) if (f.name == name) return f.description;
        return "Your preset";
    }

    juce::String getCurrentName() const { return apvts.state.getProperty ("presetName", "INIT").toString(); }

    bool load (const juce::String& name)
    {
        for (const auto& f : factory())
            if (name == f.name)
            {
                for (auto* p : apvts.processor.getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                        if (rp->paramID != "bypass")
                            setNormalised (*rp, rp->getDefaultValue());
                for (const auto& [id, value] : f.values) setParam (id, value);
                setCurrentName (name);
                return true;
            }
        if (auto xml = juce::parseXML (getUserDir().getChildFile (name + ".alpreset")))
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->hasAttribute (rp->paramID))
                        setParam (rp->paramID, (float) xml->getDoubleAttribute (rp->paramID));
            setCurrentName (name);
            return true;
        }
        return false;
    }

    juce::String save (const juce::String& requested)
    {
        auto name = juce::File::createLegalFileName (requested.trim());
        if (name.isEmpty()) return {};
        if (isFactory (name)) name << " (MINE)";
        juce::XmlElement xml ("AlloyPreset");
        xml.setAttribute ("name", name);
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (getUserDir().getChildFile (name + ".alpreset"))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = getUserDir().getChildFile (name + ".alpreset").deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("INIT");
        return ok;
    }

    void setCurrentName (const juce::String& name) { apvts.state.setProperty ("presetName", name, nullptr); }

private:
    struct Factory { juce::String name, description; std::vector<std::pair<juce::String, float>> values; };

    // Each lists only what differs from the defaults: flat, LOW at 60 Hz, LOW MID 400 Hz, HIGH MID 3 kHz, AIR 12 kHz,
    // CLEAN circuit, AUTO GAIN off. lowFreq: 0 20 Hz, 1 30, 2 60, 3 100. airFreq: 0 5k, 1 8k, 2 10k, 3 12k, 4 16k, 5 20k.
    // circuit: 0 IRON, 1 VALVE, 2 CLEAN. msN: 0 stereo, 1 mid, 2 side. Band numbers: 0 LOW, 1 LOW MID, 2 HIGH MID, 3 AIR.
    static const std::vector<Factory>& factory()
    {
        auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        static const std::vector<Factory> presets {
            { "INIT", "Flat and clean: a starting point", {} },
            // in the style of the tube program EQs (the boost-and-cut low end, the resonant top)
            { u ("TUBE PROGRAM · LOW END TRICK"), "Boost and cut the same low frequency: weight with a dip above it, no mud", { { "lowFreq", 2 }, { "lowBoost", 5 }, { "lowAtten", 4 }, { "circuit", 1 }, { "drive", 25 } } },
            { u ("TUBE PROGRAM · KICK"), "A big 60 Hz with the trick, a little click on top", { { "lowFreq", 2 }, { "lowBoost", 6 }, { "lowAtten", 3 }, { "hmFreq", 3200 }, { "hmGain", 2.5f }, { "circuit", 1 }, { "drive", 30 } } },
            { u ("TUBE PROGRAM · BASS"), "100 Hz weight that stays tight", { { "lowFreq", 3 }, { "lowBoost", 4 }, { "lowAtten", 2.5f }, { "circuit", 1 }, { "drive", 20 } } },
            { u ("TUBE PROGRAM · VOCAL AIR"), "Silky air at 12 kHz, the lows cleaned up", { { "airFreq", 3 }, { "airBoost", 4 }, { "lowFreq", 3 }, { "lowAtten", 2 }, { "circuit", 1 }, { "drive", 20 } } },
            { u ("TUBE PROGRAM · MIX SHEEN"), "A touch of sub and sheen on the whole mix", { { "lowFreq", 1 }, { "lowBoost", 2 }, { "airFreq", 4 }, { "airBoost", 3 }, { "circuit", 1 }, { "drive", 15 }, { "auto", 1 } } },
            // in the style of the British channel strips (transformers, broad musical bands)
            { u ("BRITISH CHANNEL · VOCAL"), "Less boxiness, more presence and air, iron colour", { { "lmFreq", 300 }, { "lmGain", -2.5f }, { "hmFreq", 3600 }, { "hmGain", 3 }, { "airFreq", 3 }, { "airBoost", 2 }, { "circuit", 0 }, { "drive", 35 } } },
            { u ("BRITISH CHANNEL · DRUM BUS"), "Thump and crack, pushed into the transformers", { { "lowFreq", 3 }, { "lowBoost", 3 }, { "hmFreq", 4800 }, { "hmGain", 2.5f }, { "circuit", 0 }, { "drive", 45 } } },
            { u ("BRITISH CHANNEL · GUITAR"), "Mud out, bite in", { { "lmFreq", 350 }, { "lmGain", -3 }, { "hmFreq", 1600 }, { "hmGain", 3 }, { "circuit", 0 }, { "drive", 40 } } },
            // in the style of the American console EQs (proportional Q: punchy, forward)
            { u ("AMERICAN CONSOLE · SNARE"), "Body at 200 Hz and crack at 5 kHz", { { "lmFreq", 200 }, { "lmGain", 3 }, { "hmFreq", 5000 }, { "hmGain", 4 }, { "circuit", 0 }, { "drive", 25 } } },
            { u ("AMERICAN CONSOLE · KICK PUNCH"), "Low end, the boxy part out, the beater forward", { { "lowFreq", 2 }, { "lowBoost", 4 }, { "lmFreq", 400 }, { "lmGain", -4 }, { "hmFreq", 3000 }, { "hmGain", 3.5f }, { "circuit", 0 }, { "drive", 25 } } },
            { u ("AMERICAN CONSOLE · BASS GROWL"), "Growl at 700 Hz so the bass reads on small speakers", { { "lowFreq", 3 }, { "lowBoost", 2 }, { "lmFreq", 700 }, { "lmGain", 3 }, { "circuit", 0 }, { "drive", 30 } } },
            // in the style of the mastering valve EQs (gentle, wide, open)
            { u ("MASTERING VALVE · OPEN TOP"), "A gentle lift on top and at the very bottom", { { "airFreq", 4 }, { "airBoost", 2.5f }, { "lowFreq", 1 }, { "lowBoost", 1.5f }, { "circuit", 1 }, { "drive", 12 }, { "auto", 1 } } },
            { u ("MASTERING VALVE · GENTLE SMILE"), "Low and high a little up, the mids a little down", { { "lowFreq", 2 }, { "lowBoost", 1.5f }, { "lmFreq", 500 }, { "lmGain", -1 }, { "airFreq", 3 }, { "airBoost", 1.5f }, { "circuit", 1 }, { "drive", 10 }, { "auto", 1 } } },
            // linear phase: the low end moves no phase at all
            { u ("LIN · CLEAN LOW END"), "Linear-phase sub lift and a touch less mud: the kick and bass stay locked", { { "lowFreq", 1 }, { "lowBoost", 2 }, { "lin0", 1 }, { "lmFreq", 250 }, { "lmGain", -1.5f }, { "lin1", 1 } } },
            { u ("LIN · TIGHT SUB MASTER"), "The low-end trick in linear phase, for the master", { { "lowFreq", 2 }, { "lowBoost", 2 }, { "lowAtten", 3 }, { "lin0", 1 }, { "lmFreq", 180 }, { "lmGain", -1 }, { "lin1", 1 }, { "airFreq", 4 }, { "airBoost", 1 } } },
            { u ("LIN · BASS MUD CUT"), "Mud out of a bass or a bus without smearing the low end", { { "lmFreq", 220 }, { "lmGain", -4 }, { "lin1", 1 }, { "lowFreq", 0 }, { "lowAtten", 2 }, { "lin0", 1 } } },
            { u ("LIN · MONO LOW END"), "The sides below 100 Hz turned down, in linear phase: a centred, solid low end", { { "lowFreq", 3 }, { "lowAtten", 8 }, { "ms0", 2 }, { "lin0", 1 } } },
            // hybrids: analog colour, linear-phase lows and dynamic resonance control, each band in the mode it does best
            { u ("VOCALS · MODERN POP"), "LIN low cut (no phase smear), DYN mud and sibilance control, analog air, valve after the EQ", { { "lowFreq", 3 }, { "lowAtten", 5 }, { "lin0", 1 }, { "lmFreq", 300 }, { "lmGain", -3 }, { "dyn1", 1 }, { "hmFreq", 6500 }, { "hmGain", -5 }, { "dyn2", 1 }, { "airFreq", 2 }, { "airBoost", 3 }, { "circuit", 1 }, { "drive", 25 }, { "auto", 1 } } },
            { u ("VOCALS · WARM INTIMATE"), "Tube-style chest lift and dip, DYN harshness control, silky air, iron before the EQ", { { "lowFreq", 3 }, { "lowBoost", 2 }, { "lowAtten", 4 }, { "lmFreq", 220 }, { "lmGain", 1.5 }, { "hmFreq", 3200 }, { "hmGain", -3.5 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 2.5 }, { "circuit", 0 }, { "drive", 35 }, { "post", 0 }, { "auto", 1 } } },
            { u ("VOCALS · RAP UPFRONT"), "Tight LIN low end, DYN box control, forward presence, DYN de-essing in the AIR band", { { "lowFreq", 3 }, { "lowAtten", 6 }, { "lin0", 1 }, { "lmFreq", 350 }, { "lmGain", -3 }, { "dyn1", 1 }, { "hmFreq", 2200 }, { "hmGain", 3 }, { "airFreq", 1 }, { "airAtten", 3 }, { "dyn3", 1 }, { "circuit", 0 }, { "drive", 30 }, { "auto", 1 } } },
            { u ("VOCALS · DE-MUD (DYN)"), "The 300 Hz cut only when the mud builds up; presence and air on top", { { "lmFreq", 300 }, { "lmGain", -5 }, { "dyn1", 1 }, { "hmFreq", 3000 }, { "hmGain", 2 }, { "airFreq", 3 }, { "airBoost", 2 }, { "circuit", 1 }, { "drive", 15 } } },
            { u ("VOCALS · DE-HARSH (DYN)"), "Harsh 3.5 kHz tamed only when it gets loud", { { "hmFreq", 3500 }, { "hmGain", -4 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 2 } } },
            { u ("MASTER · HYBRID POLISH"), "Clean tight sub in LIN, DYN resonance control at 3 kHz, analog air on top, a little valve, level matched", { { "lowFreq", 1 }, { "lowBoost", 2.5 }, { "lowAtten", 2 }, { "lin0", 1 }, { "lmFreq", 250 }, { "lmGain", -1 }, { "hmFreq", 3200 }, { "hmGain", -2.5 }, { "dyn2", 1 }, { "airFreq", 4 }, { "airBoost", 2 }, { "circuit", 1 }, { "drive", 15 }, { "auto", 1 } } },
            { u ("MASTER · WIDE & DEEP (M/S)"), "A mono LIN low end, DYN control of the centre's harshness, air on the sides only", { { "lowFreq", 3 }, { "lowAtten", 6 }, { "ms0", 2 }, { "lin0", 1 }, { "lmFreq", 500 }, { "lmGain", -1.5 }, { "ms1", 1 }, { "hmFreq", 4000 }, { "hmGain", -2.5 }, { "ms2", 1 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 3 }, { "ms3", 2 }, { "circuit", 1 }, { "drive", 10 }, { "auto", 1 } } },
            { u ("MASTER · LOUD & CLEAN"), "LIN low-end trick, DYN mud and edge control so it stays clean pushed hard, iron for density", { { "lowFreq", 2 }, { "lowBoost", 2 }, { "lowAtten", 3 }, { "lin0", 1 }, { "lmFreq", 300 }, { "lmGain", -2 }, { "dyn1", 1 }, { "hmFreq", 2600 }, { "hmGain", -2.5 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 1.5 }, { "circuit", 0 }, { "drive", 25 }, { "auto", 1 } } },
            { u ("MASTER · VALVE GLUE"), "Analog all the way: gentle sub and 20 kHz air, DYN 3 kHz, the valve before the EQ", { { "lowFreq", 1 }, { "lowBoost", 1.5 }, { "lowAtten", 1 }, { "lmFreq", 250 }, { "lmGain", -1 }, { "hmFreq", 3000 }, { "hmGain", -1.5 }, { "dyn2", 1 }, { "airFreq", 5 }, { "airBoost", 3 }, { "circuit", 1 }, { "drive", 30 }, { "post", 0 }, { "auto", 1 } } },
            { u ("DRUM BUS · PUNCH & SNAP"), "Tube-style kick trick, DYN box control, snare crack with proportional Q, driven iron", { { "lowFreq", 2 }, { "lowBoost", 4 }, { "lowAtten", 3 }, { "lmFreq", 400 }, { "lmGain", -3 }, { "dyn1", 1 }, { "hmFreq", 5000 }, { "hmGain", 3 }, { "airFreq", 2 }, { "airBoost", 2 }, { "circuit", 0 }, { "drive", 45 }, { "post", 0 }, { "auto", 1 } } },
            { u ("DRUM BUS · ROOM TAMER"), "Mono LIN low end, DYN ring and harshness control, wide cymbal air on the sides", { { "lowFreq", 3 }, { "lowAtten", 5 }, { "ms0", 2 }, { "lin0", 1 }, { "lmFreq", 500 }, { "lmGain", -4 }, { "dyn1", 1 }, { "hmFreq", 3000 }, { "hmGain", -3 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 3 }, { "ms3", 2 }, { "circuit", 1 }, { "drive", 25 }, { "auto", 1 } } },
            { u ("DRUM BUS · TIGHT & MODERN"), "The kick and the low mids in LIN (no smear), analog snap and air, iron after the EQ", { { "lowFreq", 2 }, { "lowBoost", 3 }, { "lowAtten", 2 }, { "lin0", 1 }, { "lmFreq", 250 }, { "lmGain", -2 }, { "lin1", 1 }, { "hmFreq", 4000 }, { "hmGain", 2.5 }, { "airFreq", 3 }, { "airBoost", 2 }, { "circuit", 0 }, { "drive", 30 }, { "auto", 1 } } },
            { u ("BASS · SOLID DI"), "LIN low-end trick (locks with the kick), DYN boom control, analog growl, string noise down", { { "lowFreq", 2 }, { "lowBoost", 4 }, { "lowAtten", 3 }, { "lin0", 1 }, { "lmFreq", 250 }, { "lmGain", -2.5 }, { "dyn1", 1 }, { "hmFreq", 900 }, { "hmGain", 3 }, { "airFreq", 0 }, { "airAtten", 4 }, { "circuit", 0 }, { "drive", 40 }, { "post", 0 }, { "auto", 1 } } },
            { u ("BASS · SYNTH SUB"), "A deep LIN sub, DYN low-mid control, presence for small speakers, the valve rounds it off", { { "lowFreq", 1 }, { "lowBoost", 4 }, { "lowAtten", 1 }, { "lin0", 1 }, { "lmFreq", 180 }, { "lmGain", -2 }, { "dyn1", 1 }, { "hmFreq", 1200 }, { "hmGain", 2.5 }, { "airFreq", 1 }, { "airAtten", 3 }, { "circuit", 1 }, { "drive", 35 }, { "auto", 1 } } },
            { u ("BASS · ROCK PICK"), "Analog weight, the honk out, the pick forward with DYN control so it never clacks", { { "lowFreq", 3 }, { "lowBoost", 3 }, { "lowAtten", 2 }, { "lmFreq", 500 }, { "lmGain", -3 }, { "hmFreq", 2500 }, { "hmGain", -3 }, { "dyn2", 1 }, { "airFreq", 0 }, { "airBoost", 1.5 }, { "circuit", 0 }, { "drive", 55 }, { "post", 0 }, { "auto", 1 } } },
            { u ("PIANO · CONCERT GRAND"), "Clean LIN low end, DYN control of chord build-up and loud hammers, open analog air, a touch of valve", { { "lowFreq", 2 }, { "lowBoost", 1.5 }, { "lowAtten", 2 }, { "lin0", 1 }, { "lmFreq", 300 }, { "lmGain", -2 }, { "dyn1", 1 }, { "hmFreq", 3000 }, { "hmGain", -2 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 2.5 }, { "circuit", 1 }, { "drive", 15 }, { "auto", 1 } } },
            { u ("PIANO · POP BRIGHT"), "A LIN low cut, DYN mud control, analog shine, the air on the sides for width", { { "lowFreq", 3 }, { "lowAtten", 4 }, { "lin0", 1 }, { "lmFreq", 400 }, { "lmGain", -2.5 }, { "dyn1", 1 }, { "hmFreq", 2500 }, { "hmGain", 2 }, { "airFreq", 2 }, { "airBoost", 3 }, { "ms3", 2 }, { "circuit", 0 }, { "drive", 20 }, { "auto", 1 } } },
            { u ("PIANO · UPRIGHT WARM"), "Tube-style weight, DYN honk control, the top softened, valve before the EQ", { { "lowFreq", 3 }, { "lowBoost", 2 }, { "lowAtten", 3 }, { "lmFreq", 800 }, { "lmGain", -2.5 }, { "dyn1", 1 }, { "hmFreq", 4000 }, { "hmGain", -1.5 }, { "airFreq", 3 }, { "airBoost", 1 }, { "circuit", 1 }, { "drive", 30 }, { "post", 0 }, { "auto", 1 } } },
            { u ("PIANO · CLARITY"), "Clearer and more open without getting thin", { { "lmFreq", 250 }, { "lmGain", -2.5f }, { "hmFreq", 4000 }, { "hmGain", 1.5f }, { "airFreq", 3 }, { "airBoost", 2 } } },
            { u ("SYNTH · WIDE PAD"), "A mono LIN low end, DYN control of build-up and resonant sweeps, air on the sides", { { "lowFreq", 3 }, { "lowAtten", 5 }, { "ms0", 2 }, { "lin0", 1 }, { "lmFreq", 350 }, { "lmGain", -2 }, { "dyn1", 1 }, { "hmFreq", 2500 }, { "hmGain", -2.5 }, { "dyn2", 1 }, { "airFreq", 3 }, { "airBoost", 3 }, { "ms3", 2 }, { "circuit", 1 }, { "drive", 20 }, { "auto", 1 } } },
            { u ("SYNTH · LEAD CUT-THROUGH"), "A LIN low cut, analog presence, DYN fizz control in the AIR band, driven iron", { { "lowFreq", 3 }, { "lowAtten", 4 }, { "lin0", 1 }, { "lmFreq", 500 }, { "lmGain", -2 }, { "hmFreq", 2000 }, { "hmGain", 3 }, { "airFreq", 1 }, { "airAtten", 2.5 }, { "dyn3", 1 }, { "circuit", 0 }, { "drive", 40 }, { "post", 0 }, { "auto", 1 } } },
            { u ("SYNTH · RESO SWEEP TAMER"), "Filter sweeps that scream: DYN on both mid bands, a clean LIN sub, a little air", { { "lowFreq", 1 }, { "lowBoost", 2 }, { "lin0", 1 }, { "lmFreq", 700 }, { "lmGain", -4 }, { "dyn1", 1 }, { "hmFreq", 3000 }, { "hmGain", -5 }, { "dyn2", 1 }, { "airFreq", 4 }, { "airBoost", 2 } } },
            { u ("SYNTH · TAME (DYN)"), "The 2.5 kHz edge pulled back when it spikes, a softer top", { { "hmFreq", 2500 }, { "hmGain", -3 }, { "dyn2", 1 }, { "airFreq", 2 }, { "airAtten", 3 }, { "circuit", 1 }, { "drive", 20 } } },
            // for what else ALLOY is used for
            { u ("MIX BUS · WIDE AIR (M/S)"), "Air on the sides only, the low sides down: wider and tighter", { { "airFreq", 3 }, { "airBoost", 4 }, { "ms3", 2 }, { "lowFreq", 3 }, { "lowAtten", 3 }, { "ms0", 2 }, { "circuit", 0 }, { "drive", 20 } } },
            { u ("MIX BUS · GLUE"), "A little weight, a little air, iron colour; the level matched", { { "lowFreq", 2 }, { "lowBoost", 1.5f }, { "airFreq", 4 }, { "airBoost", 1.5f }, { "circuit", 0 }, { "drive", 30 }, { "auto", 1 } } },
            { u ("ACOUSTIC · SPARKLE"), "Boom out, sparkle in", { { "lmFreq", 200 }, { "lmGain", -3 }, { "airFreq", 2 }, { "airBoost", 3 }, { "hmFreq", 2500 }, { "hmGain", 1 }, { "circuit", 1 }, { "drive", 10 } } },
            { u ("808 · BODY & BITE"), "The low-end trick for weight, 1.2 kHz for bite on phones", { { "lowFreq", 2 }, { "lowBoost", 4 }, { "lowAtten", 2 }, { "hmFreq", 1200 }, { "hmGain", 3 }, { "circuit", 1 }, { "drive", 35 } } },
        };
        return presets;
    }

    static void setNormalised (juce::RangedAudioParameter& p, float v) { p.beginChangeGesture(); p.setValueNotifyingHost (v); p.endChangeGesture(); }
    void setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) setNormalised (*p, p->convertTo0to1 (v)); }

    juce::AudioProcessorValueTreeState& apvts;
};
