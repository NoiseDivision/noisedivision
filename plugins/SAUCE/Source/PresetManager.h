#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>
#include <functional>

// Factory presets (built in) plus your own, saved as small XML files in
//   Windows: %APPDATA%\Noise Division\SAUCE\Presets
//   macOS:   ~/Library/Application Support/Noise Division/SAUCE/Presets
// The current preset's name is kept in the plugin state, so it comes back with the project.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}
    void setMixLockQuery (std::function<bool()> f) { mixLocked = std::move (f); }

    static juce::File getUserDir()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("SAUCE_PRESET_DIR", {});
        if (env.isNotEmpty()) return juce::File (env);
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("Noise Division").getChildFile ("SAUCE").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames() { juce::StringArray n; for (const auto& f : factory()) n.add (f.name); return n; }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.sapreset"))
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
                // the track's place in the kitchen (ROLE, GROUP, its weights) stays unless the recipe sets it
                auto listed = [&f] (const juce::String& id) { for (const auto& v : f.values) if (v.first == id) return true; return false; };
                for (auto* p : apvts.processor.getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                        if (rp->paramID != "bypass" && ! keep (rp->paramID) && (! isPlace (rp->paramID) || listed (rp->paramID)))
                            setNormalised (*rp, rp->getDefaultValue());
                for (const auto& [id, value] : f.values) if (! keep (id)) setParam (id, value);
                setCurrentName (name);
                return true;
            }
        if (auto xml = juce::parseXML (getUserDir().getChildFile (name + ".sapreset")))
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->hasAttribute (rp->paramID) && ! keep (rp->paramID) && ! isPlace (rp->paramID))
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
        juce::XmlElement xml ("SaucePreset");
        xml.setAttribute ("name", name);
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (getUserDir().getChildFile (name + ".sapreset"))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = getUserDir().getChildFile (name + ".sapreset").deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("INIT");
        return ok;
    }

    void setCurrentName (const juce::String& name) { apvts.state.setProperty ("presetName", name, nullptr); }

private:
    struct Factory { juce::String name, description; std::vector<std::pair<juce::String, float>> values; };

    // MIX LOCK keeps MIX (and itself, and IN) when a preset loads
    bool keep (const juce::String& id) const { return id == "mixlock" || id == "power" || (id == "mix" && mixLocked && mixLocked()) || id == "sclisten" || id == "delta" || id == "mono" || id == "align"; }
    std::function<bool()> mixLocked;

    static bool isPlace (const juce::String& id) { return id == "link" || id == "group" || id == "weight" || id == "midInfl" || id == "sideInfl" || id == "bodyToBase" || id == "sameRole"; }

    // Each lists only what differs from the defaults: REDUCE 6 dB, TASTE 50 %, ATTACK 10 ms, RELEASE 150 ms,
    // DEPTH 10 dB, BLEND 100 %, LOW 40 Hz, HIGH 16 kHz, SIMMER, STEREO, QUICK.
    // mode: 0 chop, 1 simmer. stereo: 0 stereo, 1 mid, 2 side, 3 M+S, 4 smart. link: 1 hero, 2 body, 3 base. quality: 1 slow-cooked.
    static const std::vector<Factory>& factory()
    {
        auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        static const std::vector<Factory> presets {
            { "INIT", "6 dB where a hero is covered, 40 Hz to 16 kHz", {} },
            // the roles
            { u ("ROLE · HERO: KICK"), "A hero that clears the middle: full weight, Mid only", { { "link", 1 }, { "weight", 100 }, { "midInfl", 100 }, { "sideInfl", 0 } } },
            { u ("ROLE · HERO: SNARE"), "A hero, a little lighter than the kick, a touch of Side", { { "link", 1 }, { "weight", 90 }, { "midInfl", 100 }, { "sideInfl", 10 } } },
            { u ("ROLE · HERO: LEAD VOCAL"), "A hero that asks for room in the middle and some in the width", { { "link", 1 }, { "weight", 85 }, { "midInfl", 85 }, { "sideInfl", 35 } } },
            { u ("ROLE · HERO: WIDE LEAD"), "A wide hero: asks for room in the Mid and the Side", { { "link", 1 }, { "weight", 80 }, { "midInfl", 75 }, { "sideInfl", 60 } } },
            { u ("ROLE · BODY"), "Bass, keys, guitars, lead synths: room for the heroes, gently, Mid and Side apart", { { "link", 2 }, { "amount", 4 }, { "range", 6 }, { "lowHz", 60 }, { "highHz", 10000 }, { "stereo", 3 } } },
            { u ("ROLE · BASE"), "Pads, reverbs, delays, atmospheres: room for the heroes and the body, the deepest", { { "link", 3 }, { "amount", 7 }, { "range", 10 }, { "release", 250 }, { "lowHz", 80 }, { "highHz", 12000 }, { "stereo", 3 }, { "bodyToBase", 1 } } },
            // the recipes
            { u ("VOCAL · OVER THE MIX"), "On the music, the vocal as the hero: room in the middle, 150 Hz to 6 kHz", { { "amount", 6 }, { "sens", 62 }, { "attack", 12 }, { "release", 140 }, { "range", 8 }, { "lowHz", 150 }, { "highHz", 6000 }, { "stereo", 1 }, { "lufs", 1 } } },
            { u ("VOCAL · GENTLE POCKET"), "A light touch: a few dB, slow, only the vocal's core", { { "amount", 3 }, { "sens", 45 }, { "attack", 20 }, { "release", 250 }, { "range", 4 }, { "lowHz", 200 }, { "highHz", 5000 } } },
            { u ("VOCAL · FAST & UPFRONT"), "Fast and deep, slow-cooked: every word on top of a dense arrangement", { { "amount", 8 }, { "sens", 70 }, { "attack", 5 }, { "release", 90 }, { "range", 10 }, { "lowHz", 120 }, { "highHz", 8000 }, { "quality", 1 } } },
            { u ("VOCAL · PADS UNDER THE AIR"), "On pads and synths: room for the vocal's presence and air, 1.5 to 12 kHz", { { "amount", 7 }, { "sens", 60 }, { "release", 300 }, { "lowHz", 1500 }, { "highHz", 12000 } } },
            { u ("VOCAL · REVERB MAKES ROOM"), "On a reverb or delay return: it steps back while the vocal sings and blooms in the gaps", { { "amount", 8 }, { "attack", 15 }, { "release", 350 }, { "range", 12 }, { "lowHz", 200 }, { "highHz", 10000 }, { "stereo", 3 }, { "sideDepth", 70 } } },
            { u ("KICK + BASS · BASS MAKES ROOM"), "On the bass, the kick as the hero: CHOP, the low end only", { { "mode", 0 }, { "amount", 8 }, { "sens", 60 }, { "attack", 2 }, { "release", 80 }, { "lowHz", 30 }, { "highHz", 250 }, { "stereo", 1 } } },
            { u ("KICK + BASS · SLOW-COOKED"), "The exact cut for kick and bass. Route the kick to the sidechain and the bass is out of the way before it lands", { { "mode", 0 }, { "quality", 1 }, { "amount", 9 }, { "attack", 1 }, { "release", 70 }, { "range", 12 }, { "lowHz", 30 }, { "highHz", 200 }, { "stereo", 1 } } },
            { u ("SNARE · CUT-THROUGH"), "On guitars or keys, the snare as the hero: the crack comes through", { { "mode", 0 }, { "amount", 6 }, { "attack", 3 }, { "release", 120 }, { "range", 8 }, { "lowHz", 150 }, { "highHz", 6000 } } },
            { u ("DRUMS · BUS OVER SYNTHS"), "On the synths, the drum bus as the hero: the hits punch through, the synths stay full between them", { { "mode", 0 }, { "amount", 5 }, { "attack", 4 }, { "release", 150 }, { "range", 6 }, { "lowHz", 60 }, { "highHz", 10000 } } },
            { u ("DRUMS · DUCK & BREATHE"), "Deep and quick: a spectral pump you can hear, on purpose", { { "mode", 0 }, { "amount", 10 }, { "sens", 70 }, { "attack", 1 }, { "release", 200 }, { "range", 14 } } },
            { u ("LEAD · SYNTHS MAKE ROOM"), "On the other synths, the lead as the hero: the lead's range, Mid and Side apart", { { "amount", 5 }, { "release", 180 }, { "range", 8 }, { "lowHz", 300 }, { "highHz", 8000 }, { "stereo", 3 } } },
            { u ("MIX · VOICE OVER MUSIC"), "Music under a speaking voice: deep, slow, AUTO SEASON keeps it even", { { "amount", 10 }, { "sens", 70 }, { "attack", 20 }, { "release", 400 }, { "range", 15 }, { "lowHz", 100 }, { "highHz", 8000 }, { "autoAmt", 1 } } },
            // the stereo field
            { u ("STEREO · KEEP THE WIDTH"), "The middle makes room, the sides mostly stay: M+S, Side at 30 %", { { "stereo", 3 }, { "sideDepth", 30 }, { "preserve", 40 } } },
            { u ("STEREO · SIDES ONLY"), "Only the sides make room: the centre of the track stays whole", { { "stereo", 2 }, { "amount", 8 }, { "lowHz", 200 }, { "highHz", 10000 } } },
            { u ("STEREO · SMART M/S"), "Mid and Side each cut only as far as they hold energy in each band", { { "stereo", 4 }, { "preserve", 50 } } },
            // the helpers
            { u ("SMART · AUTO SEASON"), "AUTO SEASON and PLATE MATCH: deeper only when the heroes are buried, the level stays fair", { { "autoAmt", 1 }, { "lufs", 1 }, { "sens", 55 } } },
            { u ("SMART · FAIR COMPARE"), "PLATE MATCH on: IN / OUT compares the space, not the level", { { "lufs", 1 } } },
        };
        return presets;
    }

    static void setNormalised (juce::RangedAudioParameter& p, float v) { p.beginChangeGesture(); p.setValueNotifyingHost (v); p.endChangeGesture(); }
    void setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) setNormalised (*p, p->convertTo0to1 (v)); }

    juce::AudioProcessorValueTreeState& apvts;
};
