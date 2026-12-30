// The lit preset button follows the preset when the host sets the parameters (not a click), on the message thread and
// from another thread. "ALL OK" at the end.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <thread>
static juce::String lit (juce::Component& c)
{
    juce::String s;
    for (auto* k : c.getChildren())
        if (auto* b = dynamic_cast<juce::ToggleButton*> (k))
            for (auto& p : MasterFuseProcessor::kPresets) if (b->getButtonText() == p.name && b->getToggleState()) s += p.name;
    return s;
}
int main()
{
    juce::ScopedJuceInitialiser_GUI gui; int fails = 0;
    MasterFuseProcessor p; p.prepareToPlay (48000, 512); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    for (int thread = 0; thread < 2; ++thread)
        for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b)
            for (int i : { a, b })
            {
                if (thread) { std::thread t ([&] { p.applyPreset (i); }); t.join(); } else p.applyPreset (i);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                const bool ok = lit (*ed) == p.kPresets[i].name && p.currentPreset() == i; if (! ok) ++fails;
                if (! ok || i == b) std::printf ("%s %s: %s to %s, lit: %s\n", ok ? "ok  " : "FAIL", thread ? "other thread" : "message thread", p.kPresets[a].name, p.kPresets[i].name, lit (*ed).toRawUTF8());
            }
    std::printf ("%s\n", fails ? "FAILED" : "ALL OK"); ed.reset(); return fails;
}
