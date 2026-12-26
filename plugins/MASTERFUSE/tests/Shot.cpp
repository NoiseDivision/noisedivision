// MfShot out.png width [id=value ...] [drawer=1] [preset=N]: the MASTERFUSE window as a PNG, this many pixels wide, with these
// parameters set (for the website's pictures). Example: MfShot main.png 1040 amount=68 preset=1
#include "PluginProcessor.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("MfShot out.png width [id=value ...] [drawer=1] [preset=N]\n"); return 1; }
    MasterFuseProcessor p;
    for (int i = 3; i < argc; ++i)
    {
        const juce::String a (argv[i]), id = a.upToFirstOccurrenceOf ("=", false, false);
        const float v = a.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (id == "drawer") p.apvts.state.setProperty ("advancedOpen", v > 0.5f, nullptr);
        else if (id == "preset") p.applyPreset ((int) v);
        else if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (800);
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d\n", argv[1], img.getWidth(), img.getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
