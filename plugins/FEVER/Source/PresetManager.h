#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>

// Factory presets (built in) plus your own, saved as small XML files in
//   Windows: %APPDATA%\Noise Division\FEVER\Presets
//   macOS:   ~/Library/Application Support/Noise Division/FEVER/Presets
// The current preset's name is kept in the plugin state, so it comes back with the project.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    static juce::File getUserDir()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("FEVER_PRESET_DIR", {});
        if (env.isNotEmpty()) return juce::File (env);
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("Noise Division").getChildFile ("FEVER").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames() { juce::StringArray n; for (const auto& f : factory()) n.add (f.name); return n; }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.fvpreset"))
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
                        if (rp->paramID != "delta" && rp->paramID != "os")
                            setNormalised (*rp, rp->getDefaultValue());
                for (const auto& [id, value] : f.values) setParam (id, value);
                setCurrentName (name);
                return true;
            }
        if (auto xml = juce::parseXML (getUserDir().getChildFile (name + ".fvpreset")))
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->hasAttribute (rp->paramID) && rp->paramID != "delta")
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
        juce::XmlElement xml ("FeverPreset");
        xml.setAttribute ("name", name);
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (rp->paramID != "delta")
                    xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (getUserDir().getChildFile (name + ".fvpreset"))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = getUserDir().getChildFile (name + ".fvpreset").deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("INIT");
        return ok;
    }

    void setCurrentName (const juce::String& name) { apvts.state.setProperty ("presetName", name, nullptr); }

private:
    struct Factory { juce::String name, description; std::vector<std::pair<juce::String, float>> values; };

    // Each lists only what differs from the defaults: TAPE, TEMPERATURE 30 %, no cuts, TILT 0, MIX 100 %, AUTO on, STEREO.
    // style: 0 TAPE, 1 IRON, 2 GERM, 3 TRIODE, 4 PENTODE. channels: 0 STEREO, 1 M/S, 2 MID
    static const std::vector<Factory>& factory()
    {
        static const std::vector<Factory> presets {
            { "INIT", "Tape at 30 %: warm, safe, a starting point", {} },
            { juce::String::fromUTF8 ("VOCAL · WARM GRIT"), "Triode grit that thickens a vocal without fuzz", { { "style", 3 }, { "temp", 42 }, { "lowcut", 90 }, { "tilt", -1.5f }, { "mix", 70 } } },
            { juce::String::fromUTF8 ("VOCAL · SOUTH BEACH"), "Tape air on top: brighter, glossier, smoother", { { "style", 0 }, { "temp", 35 }, { "lowcut", 110 }, { "tilt", 2.5f }, { "highcut", 16000 } } },
            { juce::String::fromUTF8 ("DRUMS · NEON PUNCH"), "Triode bloom on every hit, blended in parallel", { { "style", 3 }, { "temp", 68 }, { "mix", 70 }, { "bump", 1 }, { "lowcut", 40 } } },
            { juce::String::fromUTF8 ("DRUM BUS · IRON GLUE"), "Transformer weight and sizzle for the whole kit", { { "style", 1 }, { "temp", 38 }, { "mix", 80 } } },
            { juce::String::fromUTF8 ("SNARE · CRACK"), "Pentode edge that pushes the snare forward", { { "style", 4 }, { "temp", 55 }, { "lowcut", 150 }, { "tilt", 1.5f }, { "mix", 65 } } },
            { juce::String::fromUTF8 ("BASS · MIDNIGHT"), "Germanium weight on the middle only, above the sub", { { "style", 2 }, { "temp", 55 }, { "channels", 2 }, { "bandlo", 70 }, { "highcut", 9000 } } },
            { juce::String::fromUTF8 ("808 · GRIT"), "Harmonics so the 808 reads on phones; the sub stays clean", { { "style", 4 }, { "temp", 72 }, { "lowcut", 28 }, { "bump", 1 }, { "bandlo", 90 }, { "highcut", 9000 } } },
            { juce::String::fromUTF8 ("GUITAR · CAB"), "Germanium into a steep speaker-like top cut", { { "style", 2 }, { "temp", 85 }, { "lowcut", 80 }, { "highcut", 4800 }, { "steep", 1 } } },
            { juce::String::fromUTF8 ("SYNTH · GLOW"), "Tape softens and rounds a harsh synth", { { "style", 0 }, { "temp", 55 }, { "tilt", -2.0f } } },
            { juce::String::fromUTF8 ("MASTER · KISS"), "A touch of tape on the master; the low end stays clean", { { "style", 0 }, { "temp", 30 }, { "bandlo", 120 } } },
            { juce::String::fromUTF8 ("LO-FI · AM RADIO"), "Narrow, hot and distant", { { "style", 4 }, { "temp", 88 }, { "lowcut", 420 }, { "highcut", 3400 }, { "steep", 1 } } },
            { juce::String::fromUTF8 ("HOT · FULL FEVER"), "Near the top of TEMPERATURE: real distortion, blended in", { { "style", 3 }, { "temp", 94 }, { "mix", 60 } } },
        };
        return presets;
    }

    static void setNormalised (juce::RangedAudioParameter& p, float v) { p.beginChangeGesture(); p.setValueNotifyingHost (v); p.endChangeGesture(); }
    void setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) setNormalised (*p, p->convertTo0to1 (v)); }

    juce::AudioProcessorValueTreeState& apvts;
};
