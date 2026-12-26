// SnShot out.png width [id=value ...]: the SNAPLINE window as a PNG, this many pixels wide, with these parameters set
// (for the website's pictures)
#include "PluginProcessor.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("SnShot out.png width [id=value ...]\n"); return 1; }
    FlatlineProcessor p;
    for (int i = 3; i < argc; ++i)
    {
        const juce::String a (argv[i]), id = a.upToFirstOccurrenceOf ("=", false, false);
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    }
    p.prepareToPlay (48000, 512);
    // SN_VIEW=load: the meter column's LOAD page; SN_AUDIO=file.raw (stereo float, 48 kHz): played through first
    if (const char* v = std::getenv ("SN_VIEW")) p.apvts.state.setProperty ("meterView", juce::String (v) == "load" ? 1 : 0, nullptr);
    if (const char* a = std::getenv ("SN_AUDIO"))
    {
        juce::MemoryBlock mb; juce::File (a).loadFileAsData (mb);
        const auto* d = static_cast<const float*> (mb.getData()); const int n = (int) (mb.getSize() / 8);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            for (int i = 0; i < 512; ++i) { b.setSample (0, i, d[2 * (at + i)]); b.setSample (1, i, d[2 * (at + i) + 1]); }
            p.processBlock (b, midi);
        }
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    if (std::getenv ("SN_DRAWER"))   // the clipper's drawer open
        if (auto* fc = ed->findChildWithID ("content"))
            if (auto* b = dynamic_cast<juce::Button*> (fc->findChildWithID ("drawerBtn"))) { b->setToggleState (true, juce::sendNotification); b->onClick(); }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
    if (std::getenv ("SN_TIPS"))   // the hover readouts, row by row
        if (auto* fc = ed->findChildWithID ("content") != nullptr ? dynamic_cast<FlatContent*> (ed->findChildWithID ("content")) : nullptr)
            for (int y : { 291, 313, 335, 357, 379, 401, 420, 430 })
                std::printf ("---- y %d\n%s\n", y, fc->loadTip ({ y == 430 ? 1320 : 1200, y }).toRawUTF8());
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d (editor %dx%d)\n", argv[1], img.getWidth(), img.getHeight(), ed->getWidth(), ed->getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
