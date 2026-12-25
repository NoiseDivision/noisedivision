// AzShot out.png width [id=value ...]: the AZIMOTH window as a PNG, this many pixels wide, with these parameters set
// (for the website's pictures). Example: AzShot hero.png 2200 duck=40 heat=12
#include "PluginProcessor.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("AzShot out.png width [id=value ...]\n"); return 1; }
    AzimothProcessor p; p.setParam ("link", 0);
    for (int i = 3; i < argc; ++i) { const juce::String a (argv[i]); p.setParam (a.upToFirstOccurrenceOf ("=", false, false), a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()); }
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);        // (the timers lay everything out)
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d\n", argv[1], img.getWidth(), img.getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
