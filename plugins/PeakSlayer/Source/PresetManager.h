#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

// Factory presets (built in) plus user presets saved as small XML files in
//   Windows: %APPDATA%\PeakSlayer\Presets
//   macOS:   ~/Library/Application Support/PeakSlayer/Presets
// The current preset name is kept in the plugin state, so it is restored with the project.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    static juce::File getUserDir()
    {
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");     // ~/Library/Application Support
       #endif
        return base.getChildFile ("PeakSlayer").getChildFile ("Presets");
    }

    static juce::StringArray getFactoryNames()
    {
        juce::StringArray names;
        for (const auto& f : factory()) names.add (f.name);
        return names;
    }

    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*" + extension()))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }

    static bool isFactory (const juce::String& name) { return getFactoryNames().contains (name); }

    juce::String getCurrentName() const
    {
        return apvts.state.getProperty ("presetName", "Default").toString();
    }

    bool load (const juce::String& name)
    {
        for (const auto& f : factory())
        {
            if (name == f.name)
            {
                resetToDefaults();             // everything a preset doesn't set starts from its default
                setParam ("clip",  f.clip11 / 11.0f);
                setParam ("shape", f.shape);
                setParam ("in",    f.inDb);
                setParam ("out",   f.outDb);
                setParam ("hpf",   20.0f);     // filters off
                setParam ("lpf",   20000.0f);
                setParam ("mix",   100.0f);    // fully wet
                setParam ("mode",  (float) f.mode);
                setParam ("asym",  f.asym);
                setParam ("erode", f.erode);
                setParam ("edge",  f.edge);
                setParam ("tilt",  f.tilt);
                setParam ("hide",  f.hide);
                setCurrentName (name);
                return true;
            }
        }

        if (auto xml = juce::parseXML (fileFor (name)))
        {
            // a preset saved before v1.1 has no MODE etc.: those go back to their defaults (DRUMS, lines linked),
            // so it sounds as it did
            for (auto* p : apvts.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    if (xml->hasAttribute (rp->paramID))
                        setParam (rp->paramID, (float) xml->getDoubleAttribute (rp->paramID));
                    else if (rp->paramID == "lows")
                        setParam ("lows", 0.0f);        // a preset saved before 1.3: the clip band as it was (SPLIT)
                    else if (rp->paramID != "hq" && rp->paramID != "safe")
                        setNormalised (*rp, rp->getDefaultValue());
                }

            setCurrentName (name);
            return true;
        }

        return false;
    }

    // Saves the current settings. Returns the name actually used (empty on failure).
    juce::String save (const juce::String& requestedName)
    {
        auto name = juce::File::createLegalFileName (requestedName.trim());
        if (name.isEmpty())
            return {};
        if (isFactory (name))
            name << " (User)"; // factory presets can't be overwritten

        juce::XmlElement xml ("PeakSlayerPreset");
        xml.setAttribute ("name", name);

        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));

        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (fileFor (name)))
            return {};

        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name))
            return false;

        const bool ok = fileFor (name).deleteFile();
        if (ok && getCurrentName() == name)
            setCurrentName ("Default");
        return ok;
    }

private:
    // mode: 0 CLEAN, 1 DRUMS, 2 MASK, 3 SLAY (the erosion clipper). The first five are the v1.0 presets (DRUMS), unchanged
    struct Factory { const char* name; float clip11, shape, inDb, outDb; int mode = 1; float asym = 0.0f, erode = 2.0f, edge = 70.0f, tilt = 0.0f, hide = 10.0f; };

    static const std::array<Factory, 14>& factory()
    {
        static const std::array<Factory, 14> presets {{
            { "Default",     0.0f,  0.0f, 0.0f,  0.0f },
            { "Balanced",    6.5f,  0.0f, 0.0f,  0.0f },
            { "Soft Glue",   3.5f, -0.6f, 0.0f,  0.0f },
            { "Hard Slam",   8.0f,  0.7f, 0.0f,  0.0f },
            { "To Eleven",  11.0f,  1.0f, 0.0f, -3.0f },
            { "Clean Master",      3.5f,  0.0f, 0.0f, 0.0f, 0 },
            { "Clean Hard Edge",   6.0f,  0.8f, 0.0f, 0.0f, 0 },
            { "Drum Bus Asym",     6.0f,  0.2f, 0.0f, 0.0f, 1, 3.0f },
            { "Mask Master",       4.5f,  0.0f, 0.0f, 0.0f, 2, 0.0f, 2.0f, 70.0f, 0.0f, 10.0f },
            { "Mask Loud",         7.5f,  0.0f, 0.0f, 0.0f, 2, 0.0f, 2.0f, 70.0f, 0.0f, 6.0f },
            { "Slay Air",         5.0f,  0.3f, 0.0f, 0.0f, 3, 0.0f, 2.0f, 70.0f, 30.0f },
            { "Slay Drums",       7.0f,  0.5f, 0.0f, 0.0f, 3, 0.0f, 3.0f, 70.0f, 0.0f },
            { "Slay Bass Grit",   7.5f,  0.6f, 0.0f, 0.0f, 3, 2.5f, 4.0f, 30.0f, -40.0f },
            { "Slay Shredder",  10.0f,  1.0f, 0.0f, -2.0f, 3, 0.0f, 6.0f, 0.0f, 60.0f },
        }};
        return presets;
    }

    void resetToDefaults()
    {
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (rp->paramID != "hq" && rp->paramID != "safe" && rp->paramID != "dither" && rp->paramID != "delta")   // the quality / safety / export / listening switches stay as set
                    setNormalised (*rp, rp->getDefaultValue());
    }

    static void setNormalised (juce::RangedAudioParameter& p, float v)
    {
        p.beginChangeGesture(); p.setValueNotifyingHost (v); p.endChangeGesture();
    }

    static juce::String extension() { return ".pspreset"; }
    static juce::File fileFor (const juce::String& name) { return getUserDir().getChildFile (name + extension()); }

    void setCurrentName (const juce::String& name) { apvts.state.setProperty ("presetName", name, nullptr); }

    void setParam (const juce::String& id, float realValue)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (realValue));
            p->endChangeGesture();
        }
    }

    juce::AudioProcessorValueTreeState& apvts;
};
