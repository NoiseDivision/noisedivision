// PsShot out.png width [id=value ...]: the PEAKSLAYER window as a PNG, this many pixels wide, with these parameters set
// (for the website's pictures)
#include "PluginProcessor.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("PsShot out.png width [id=value ...]\n"); return 1; }
    PeakSlayerProcessor p;
    for (int i = 3; i < argc; ++i)
    {
        const juce::String a (argv[i]), id = a.upToFirstOccurrenceOf ("=", false, false);
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    }
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (800);
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d (editor %dx%d)\n", argv[1], img.getWidth(), img.getHeight(), ed->getWidth(), ed->getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
