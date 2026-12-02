#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>
#include <functional>

// Factory presets (built in) plus your own, saved as small XML files in
//   Windows: %APPDATA%\Noise Division\SOLID\Presets
//   macOS:   ~/Library/Application Support/Noise Division/SOLID/Presets
// The current preset's name is kept in the plugin state, so it comes back with the project.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}
    void setMixLockQuery (std::function<bool()> f) { mixLocked = std::move (f); }

    static juce::File getUserDir()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("SOLID_PRESET_DIR", {});
        if (env.isNotEmpty()) return juce::File (env);
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("Noise Division").getChildFile ("SOLID").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames() { juce::StringArray n; for (const auto& f : factory()) n.add (f.name); return n; }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.sdpreset"))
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
                        if (rp->paramID != "bypass" && ! keep (rp->paramID))
                            setNormalised (*rp, rp->getDefaultValue());
                for (const auto& [id, value] : f.values) if (! keep (id)) setParam (id, value);
                setCurrentName (name);
                return true;
            }
        if (auto xml = juce::parseXML (getUserDir().getChildFile (name + ".sdpreset")))
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->hasAttribute (rp->paramID) && ! keep (rp->paramID))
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
        juce::XmlElement xml ("SolidPreset");
        xml.setAttribute ("name", name);
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (getUserDir().getChildFile (name + ".sdpreset"))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = getUserDir().getChildFile (name + ".sdpreset").deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("INIT");
        return ok;
    }

    void setCurrentName (const juce::String& name) { apvts.state.setProperty ("presetName", name, nullptr); }

private:
    struct Factory { juce::String name, description; std::vector<std::pair<juce::String, float>> values; };

    // MIX LOCK keeps MIX (and itself, and IN) when a preset loads
    bool keep (const juce::String& id) const { return id == "mixlock" || id == "power" || (id == "mix" && mixLocked && mixLocked()); }
    std::function<bool()> mixLocked;

    // Each lists only what differs from the defaults: THRESHOLD 0, 2:1, 30 ms, AUTO, MAKEUP 0, RANGE off, SC HPF off,
    // MIX 100 %, LINK on. ratio: 0 1.5, 1 2, 2 4, 3 10. attack: 0 .1, 1 .3, 2 1, 3 3, 4 10, 5 30 ms. release: 0 .1, 1 .3, 2 .6, 3 1.2, 4 AUTO.
    // flavour: 0 classic, 1 smooth, 2 punch. antipump: 0 off, 1 warn, 2 fix. analog: 0 off, 1 on, 2 on + noise.
    static const std::vector<Factory>& factory()
    {
        auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        static const std::vector<Factory> presets {
            { "INIT", "2:1, 30 ms, AUTO: the classic starting point", {} },
            // the settings our tester uses most on the mix bus
            { u ("MIX · SUBTLE GLUE"), "2:1, 10 ms, AUTO: a few dB that hold the mix together", { { "threshold", 10 }, { "attack", 4 }, { "makeup", 4.5f } } },
            { u ("MIX · CLASSIC CENTER"), "2:1, 30 ms, 0.1 s: barely touching, just the centre firmer", { { "threshold", 13.5f }, { "release", 0 }, { "makeup", 0.9f } } },
            { u ("MIX · LOUD MASTER BUS"), "2:1, 1 ms, AUTO: dense and loud, the peaks caught", { { "threshold", 7.3f }, { "attack", 2 }, { "makeup", 7.3f } } },
            { u ("MIX · ONE FOR ALL"), "2:1, 30 ms, 0.1 s, ANALOG: a touch of glue that suits almost any mix", { { "threshold", 13.5f }, { "release", 0 }, { "makeup", 1.5f }, { "analog", 1 } } },
            { u ("MIX · CONSOLE MASTER BUS"), "4:1, 1 ms, AUTO, ANALOG: the classic console master bus sound, firm and forward", { { "threshold", 12.1f }, { "ratio", 2 }, { "attack", 2 }, { "makeup", 1.6f }, { "analog", 1 } } },
            { u ("MIX · PUMPING"), "10:1, 10 ms, 0.1 s, ANALOG: the mix breathes with the kick, on purpose (ANTI-PUMP off)", { { "threshold", -6.6f }, { "ratio", 3 }, { "attack", 4 }, { "release", 0 }, { "makeup", 1.4f }, { "analog", 1 }, { "antipump", 0 } } },
            // the helpers at work
            { u ("MASTER · GENTLE GLUE"), "SMOOTH auto release, LUFS MATCH and TONE LOCK on, ANTI-PUMP fixes: judge it fairly", { { "threshold", 10 }, { "flavour", 1 }, { "lufs", 1 }, { "tone", 1 }, { "antipump", 2 }, { "scHpf", 60 }, { "target", 1.5f } } },
            { u ("MASTER · LOUD & PUNCHY"), "PUNCH auto release, a 90 Hz sidechain filter so the kick doesn't pump it, PEAK CLIP", { { "threshold", 8 }, { "flavour", 2 }, { "scHpf", 90 }, { "peakclip", 1 }, { "makeup", 3 }, { "lufs", 1 } } },
            // SOLID's helpers doing the work
            { u ("SMART · FAIR COMPARE"), "Subtle glue with LUFS MATCH and TONE LOCK: IN / OUT changes only the dynamics, not the level or the tone", { { "threshold", 10 }, { "attack", 4 }, { "lufs", 1 }, { "tone", 1 }, { "analog", 1 } } },
            { u ("SMART · NO-PUMP MASTER"), "SMOOTH auto release, 80 Hz sidechain filter, ANTI-PUMP FIX: glue that never breathes", { { "threshold", 9 }, { "flavour", 1 }, { "scHpf", 80 }, { "antipump", 2 }, { "lufs", 1 }, { "analog", 1 } } },
            { u ("SMART · TEMPO GROOVE"), "4:1, 10 ms, PUNCH auto release locked to the tempo: the gain is back before every beat", { { "threshold", 6 }, { "ratio", 2 }, { "attack", 4 }, { "flavour", 2 }, { "tempo", 1 }, { "analog", 1 } } },
            { u ("SMART · PARALLEL PUNCH"), "10:1, 0.1 ms, PUNCH auto release blended to 45 %, PEAK CLIP and LUFS MATCH: thick, loud, still punchy", { { "threshold", 2 }, { "ratio", 3 }, { "attack", 0 }, { "flavour", 2 }, { "mix", 45 }, { "peakclip", 1 }, { "lufs", 1 }, { "analog", 1 } } },
            { u ("SMART · WIDE M/S MASTER"), "Mid and side apart, TONE LOCK and LUFS MATCH: the centre glued, the width untouched", { { "threshold", 10 }, { "ms", 1 }, { "attack", 4 }, { "tone", 1 }, { "lufs", 1 } } },
            { u ("SMART · RANGE-LIMITED GLUE"), "4:1 with RANGE at 3 dB: firm on the loud parts, it can never squash", { { "threshold", 6 }, { "ratio", 2 }, { "range", 3 }, { "attack", 5 }, { "analog", 1 } } },
            { u ("MIX BUS · CENTER GLUE (M/S)"), "Mid and side compressed apart: the centre glued, the width left open", { { "threshold", 9 }, { "ms", 1 }, { "attack", 4 } } },
            { u ("MIX BUS · PUMP IN TIME"), "4:1, AUTO PUNCH locked to the tempo: pumping on purpose, in the groove", { { "threshold", 4 }, { "ratio", 2 }, { "attack", 4 }, { "flavour", 2 }, { "tempo", 1 }, { "antipump", 0 } } },
            { u ("DRUM BUS · PUNCH"), "4:1, 30 ms, 0.1 s: the hits come through, the room comes up between them", { { "threshold", 4 }, { "ratio", 2 }, { "release", 0 }, { "scHpf", 60 }, { "makeup", 3 } } },
            { u ("DRUM BUS · SMASH (PARALLEL)"), "10:1, the fastest attack, 0.1 s, blended to 40 %", { { "threshold", 0 }, { "ratio", 3 }, { "attack", 0 }, { "release", 0 }, { "mix", 40 }, { "makeup", 8 }, { "analog", 1 } } },
            { u ("VOCAL BUS · CONTROL"), "4:1, 3 ms, 0.3 s: the level steady, the low end out of the detector", { { "threshold", 4 }, { "ratio", 2 }, { "attack", 3 }, { "release", 1 }, { "scHpf", 120 }, { "makeup", 2 } } },
            { u ("SYNTH BUS · WIDE GLUE"), "2:1, SMOOTH auto release, 150 Hz sidechain filter: pads that sit, no breathing", { { "threshold", 8 }, { "flavour", 1 }, { "scHpf", 150 }, { "antipump", 2 }, { "makeup", 2 } } },
        };
        return presets;
    }

    static void setNormalised (juce::RangedAudioParameter& p, float v) { p.beginChangeGesture(); p.setValueNotifyingHost (v); p.endChangeGesture(); }
    void setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) setNormalised (*p, p->convertTo0to1 (v)); }

    juce::AudioProcessorValueTreeState& apvts;
};
