#pragma once
// VITALS: the settings that belong to this computer, not to a project: how it draws (quality, the GPU) and the help.
// One small file beside your layouts: Noise Division/VITALS/Settings.xml. Read once, written whenever one changes.
#include <juce_data_structures/juce_data_structures.h>

namespace vt::prefs
{
enum Quality { Low = 0, Medium = 1, High = 2 };

inline juce::File file()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("VITALS_SETTINGS_FILE", {});
    if (env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("VITALS").getChildFile ("Settings.xml");
}
inline juce::ValueTree& tree()
{
    static juce::ValueTree t = []
    {
        if (auto xml = juce::XmlDocument::parse (file())) { auto v = juce::ValueTree::fromXml (*xml); if (v.hasType ("VITALS_SETTINGS")) return v; }
        return juce::ValueTree ("VITALS_SETTINGS");
    }();
    return t;
}
inline juce::var get (const char* name, const juce::var& def) { return tree().getProperty (name, def); }
inline void set (const char* name, const juce::var& v)
{
    if (tree().getProperty (name) == v) return;
    tree().setProperty (name, v, nullptr);
    file().getParentDirectory().createDirectory();
    if (auto xml = tree().createXml()) xml->writeTo (file());
}

inline bool gpu()      { return (bool) get ("gpu", false); }
inline int quality()   { return juce::jlimit (0, 2, (int) get ("quality", (int) Medium)); }
inline bool help()     { return (bool) get ("help", false); }

// frames per second: the modules (the monitor, SHOT) and the strip, for each quality
inline int moduleFps (int q) { return q == High ? 60 : q == Medium ? 30 : 20; }
inline int stripFps (int q)  { return q == Low ? 30 : 60; }
}
