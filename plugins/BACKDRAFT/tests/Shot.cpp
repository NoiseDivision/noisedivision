// Pictures of the window for the website and the manual: Shot <folder> <short vocal.wav> <cymbal.wav>
#include "PluginEditor.h"
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
struct Head : juce::AudioPlayHead { juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (140); p.setIsPlaying (true); return p; } };
int main (int argc, char** argv)
{
    if (argc < 4) return 1; juce::ScopedJuceInitialiser_GUI gui; const juce::File dir (argv[1]); dir.createDirectory(); Head h;
    using Set = std::vector<std::pair<const char*, float>>;
    auto shot = [&] (const char* name, const char* sample, int lane, const Set& set, double play = -1)
    {
        BackdraftProcessor p; p.setPlayHead (&h); p.prepareToPlay (48000, 512); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; p.processBlock (b, m); p.loadSample (juce::File (sample));
        for (auto& [i, v] : set) p.setParam (i, v); pump (150); for (int i = 0; i < 400 && p.rendering(); ++i) pump (30); p.renderNow(); pump (100);
        if (play > 0) { p.preview(); const auto r = p.latest(); for (long i = 0; i < (long) (play * r->length); i += 512) p.processBlock (b, m); }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& ui = dynamic_cast<BackdraftEditor*> (ed.get())->ui(); ui.showLane (lane); ui.pullNow();
        const auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f); const auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o); std::printf ("%s\n", name);
    };
    const char *vox = argv[2], *cym = argv[3];
    shot ("hero", vox, bd::Filter, { { "drop", 3 }, { "rise", 34 }, { "l1a", 0.35f }, { "l1c", 0.25f }, { "nType", 1 }, { "nLevel", -14 }, { "fx0on", 1 }, { "rvLen", 1.6f } });
    shot ("downlifter", cym, bd::Filter, { { "type", 1 }, { "len", 3 }, { "echo", 0 }, { "l1a", 0.25f }, { "l1c", 0.2f }, { "nType", 2 }, { "fx2on", 1 } });
    shot ("drone", vox, bd::Width, { { "type", 2 }, { "len", 3 }, { "echo", 0 }, { "shimmer", 55 }, { "fx1on", 1 }, { "l3a", 0.3f }, { "l3b", 0.75f } });
    shot ("after", vox, bd::Filter, { { "drop", 1 }, { "len", 1 }, { "rvAmt", 100 }, { "rvLen", 5 }, { "l1a", 0.4f }, { "l1d", 1.0f }, { "l1e", 0.3f }, { "l1f", -0.2f } });
    shot ("pitch", vox, bd::Pitch, { { "drop", 2 }, { "len", 3 }, { "eSpeed", 2 }, { "l2a", 0.25f }, { "l2c", 0.35f }, { "rvLen", 1.5f } }, 0.55);
    return 0;
}
