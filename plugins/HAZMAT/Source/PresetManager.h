#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>

// Factory presets (built in) plus user presets saved as small XML files in
//   Windows: %APPDATA%\HAZMAT\Presets
//   macOS:   ~/Library/Application Support/HAZMAT/Presets
// A preset holds every parameter and the four macros (names and what they move).
class PresetManager
{
public:
    using MacroSetter = std::function<void (juce::ValueTree)>;
    PresetManager (juce::AudioProcessorValueTreeState& s, MacroSetter defaults) : apvts (s), defaultMacros (std::move (defaults)) {}

    static constexpr int kMaxDescription = 70;

    static juce::File getUserDir()
    {
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("HAZMAT").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames() { juce::StringArray n; for (auto& f : factory()) n.add (f.name); return n; }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.hazmatpreset"))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }
    static bool isFactory (const juce::String& name) { return getFactoryNames().contains (name); }
    static juce::String getDescription (const juce::String& name)
    {
        for (auto& f : factory()) if (f.name == name) return f.description;
        if (auto xml = juce::parseXML (fileFor (name))) { auto d = xml->getStringAttribute ("description").trim(); if (d.isNotEmpty()) return d; }
        return "Your preset";
    }

    juce::String getCurrentName() const { return apvts.state.getProperty ("presetName", "Default").toString(); }
    void setCurrentName (const juce::String& n) { apvts.state.setProperty ("presetName", n, nullptr); }

    bool load (const juce::String& name)
    {
        for (const auto& f : factory())
            if (f.name == name)
            {
                for (auto* p : apvts.processor.getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                        if (! rp->paramID.startsWith ("macro"))
                            rp->setValueNotifyingHost (rp->getDefaultValue());
                for (const auto& [id, v] : f.values) setParam (id, v);
                auto m = apvts.state.getOrCreateChildWithName ("MACROS", nullptr);
                defaultMacros (m);
                setCurrentName (name);
                return true;
            }
        if (auto xml = juce::parseXML (fileFor (name)))
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->hasAttribute (rp->paramID))
                        setParam (rp->paramID, (float) xml->getDoubleAttribute (rp->paramID));
            if (auto* mx = xml->getChildByName ("MACROS"))
            {
                auto m = apvts.state.getOrCreateChildWithName ("MACROS", nullptr);
                m.copyPropertiesAndChildrenFrom (juce::ValueTree::fromXml (*mx), nullptr);
            }
            setCurrentName (name);
            return true;
        }
        return false;
    }

    juce::String save (const juce::String& requested, const juce::String& description)
    {
        auto name = juce::File::createLegalFileName (requested.trim());
        if (name.isEmpty()) return {};
        if (isFactory (name)) name << " (User)";
        juce::XmlElement xml ("HazmatPreset");
        xml.setAttribute ("name", name);
        xml.setAttribute ("description", description.trim().substring (0, kMaxDescription));
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        if (auto m = apvts.state.getChildWithName ("MACROS"); m.isValid())
            if (auto e = m.createXml()) xml.addChildElement (e.release());
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (fileFor (name))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = fileFor (name).deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("Default");
        return ok;
    }

private:
    struct Factory { juce::String name, description; std::vector<std::pair<juce::String, float>> values; };

    static const std::vector<Factory>& factory()
    {
        static const std::vector<Factory> f {
            { "Default", "Everything at zero: nothing changes until you turn something up", {} },
            { juce::String::fromUTF8 ("BUS · FRONT ROW"), "Hits jump forward, tube parallel underneath",
              { { "punch", 4.5f }, { "crisp", 3.5f }, { "glue", 40.f }, { "dark", -12.f }, { "balKick", 20.f }, { "balSnare", 30.f }, { "balHats", -10.f },
                { "cThresh", -18.f }, { "cRatio", 6.f }, { "cAttack", 3.f }, { "cRelease", 80.f }, { "dirtType", 1.f }, { "drive", 14.f }, { "tone", 20.f },
                { "hp", 120.f }, { "lp", 9500.f }, { "compBlend", 30.f }, { "dirtBlend", 25.f }, { "clip", 2.f }, { "levelMatch", 1.f } } },
            { juce::String::fromUTF8 ("BUS · SMASH ROOM"), "Crushed parallel comp pumping under clean hits",
              { { "punch", 3.f }, { "crisp", 2.f }, { "glue", 30.f }, { "cThresh", -32.f }, { "cRatio", 12.f }, { "cAttack", 0.6f }, { "cRelease", 140.f },
                { "order", 1.f }, { "dirtType", 0.f }, { "drive", 8.f }, { "hp", 90.f }, { "lp", 12000.f }, { "compBlend", 60.f }, { "dirtBlend", 20.f }, { "clip", 2.f }, { "levelMatch", 1.f } } },
            { juce::String::fromUTF8 ("BUS · GLUE ONLY"), "Just holds the kit together", { { "punch", 1.5f }, { "crisp", 1.f }, { "glue", 65.f } } },
            { juce::String::fromUTF8 ("BUS · TAPE WARM"), "Rounder, warmer, still punchy",
              { { "punch", 3.f }, { "crisp", 1.f }, { "glue", 30.f }, { "dark", 30.f }, { "dirtType", 0.f }, { "drive", 12.f }, { "order", 2.f },
                { "cThresh", -20.f }, { "cRatio", 3.f }, { "compBlend", 40.f }, { "dirtBlend", 35.f }, { "hp", 60.f }, { "lp", 14000.f } } },
            { juce::String::fromUTF8 ("BUS · CRUSHED"), "Bit-crushed grit on top, the low end stays clean",
              { { "punch", 4.f }, { "crisp", 3.f }, { "dirtType", 3.f }, { "drive", 20.f }, { "order", 2.f }, { "cThresh", -24.f }, { "cRatio", 4.f },
                { "hp", 300.f }, { "lp", 16000.f }, { "compBlend", 15.f }, { "dirtBlend", 30.f } } },
            { juce::String::fromUTF8 ("BUS · DARK HEAVY"), "Big and dark, hits still cut",
              { { "punch", 6.f }, { "crisp", 0.f }, { "glue", 30.f }, { "dark", 60.f }, { "balKick", 30.f }, { "dirtType", 1.f }, { "drive", 16.f },
                { "compBlend", 20.f }, { "dirtBlend", 25.f }, { "lp", 7000.f }, { "clip", 2.f } } },
            { juce::String::fromUTF8 ("BUS · FUZZ WALL"), "Fuzzed parallel for a wall of drums",
              { { "punch", 4.f }, { "crisp", 2.f }, { "dirtType", 2.f }, { "drive", 18.f }, { "tone", -20.f }, { "order", 0.f }, { "cThresh", -26.f },
                { "cRatio", 8.f }, { "hp", 150.f }, { "lp", 8000.f }, { "compBlend", 35.f }, { "dirtBlend", 40.f }, { "clip", 0.f }, { "levelMatch", 1.f } } },
            { juce::String::fromUTF8 ("KICK · CHEST HIT"), "More thump on the beater, a shorter tail",
              { { "mode", 1.f }, { "punch", 6.f }, { "crisp", 2.f }, { "bodyHz", 55.f }, { "clickHz", 3400.f }, { "tail", -2.f }, { "glue", 15.f } } },
            { juce::String::fromUTF8 ("KICK · CLICKY"), "Beater click up front, cleaner tail",
              { { "mode", 1.f }, { "punch", 4.f }, { "crisp", 8.f }, { "bodyHz", 60.f }, { "clickHz", 4500.f }, { "tail", -4.f } } },
            { juce::String::fromUTF8 ("KICK · LONG BOOM"), "Longer, rounder low end",
              { { "mode", 1.f }, { "punch", 3.f }, { "crisp", 0.f }, { "bodyHz", 48.f }, { "clickHz", 3000.f }, { "tail", 6.f }, { "dark", 20.f } } },
            { juce::String::fromUTF8 ("SNARE · CRACK"), "Sharp crack, short ring",
              { { "mode", 2.f }, { "punch", 7.f }, { "crisp", 5.f }, { "bodyHz", 200.f }, { "clickHz", 5000.f }, { "tail", -2.f } } },
            { juce::String::fromUTF8 ("SNARE · FAT"), "Thick body, tape underneath",
              { { "mode", 2.f }, { "punch", 4.f }, { "crisp", 2.f }, { "bodyHz", 180.f }, { "clickHz", 4500.f }, { "tail", 5.f }, { "dark", 20.f },
                { "dirtType", 0.f }, { "drive", 12.f }, { "compBlend", 20.f }, { "dirtBlend", 40.f } } },
            { juce::String::fromUTF8 ("HATS · TIGHT"), "Short, crisp hats",
              { { "mode", 3.f }, { "punch", 3.f }, { "crisp", 4.f }, { "bodyHz", 600.f }, { "clickHz", 8000.f }, { "tail", -6.f } } },
            { juce::String::fromUTF8 ("HATS · LIFTED"), "Open, airy top without harshness",
              { { "mode", 3.f }, { "punch", 1.5f }, { "crisp", 1.f }, { "bodyHz", 600.f }, { "clickHz", 8000.f }, { "air", 70.f } } },
            { juce::String::fromUTF8 ("HATS · SILK"), "Softer top, no harsh edge",
              { { "mode", 3.f }, { "punch", 0.f }, { "crisp", 2.f }, { "bodyHz", 600.f }, { "clickHz", 9000.f }, { "dark", 25.f } } },
            { juce::String::fromUTF8 ("TOMS · THUNDER"), "Bigger toms with a longer ring",
              { { "mode", 4.f }, { "punch", 6.f }, { "crisp", 2.f }, { "bodyHz", 100.f }, { "clickHz", 3000.f }, { "tail", 4.f } } },
        };
        return f;
    }

    void setParam (const juce::String& id, float value)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
    static juce::File fileFor (const juce::String& name) { return getUserDir().getChildFile (name + ".hazmatpreset"); }

    juce::AudioProcessorValueTreeState& apvts;
    MacroSetter defaultMacros;
};
