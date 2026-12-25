// TpShot out.png width [id=value ...]: the TRANSPLANT window as a PNG, this many pixels wide, with these parameters set
// (for the website's pictures). Example: TpShot meters.png 2200 meters=1 play=12 (meters=1 opens METERS)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("TpShot out.png width [id=value ...]\n"); return 1; }
    TransplantProcessor p; bool meters = false;
    double play = 0;     // play=seconds: noise through the plugin first, so its meters read something
    for (int i = 3; i < argc; ++i)
    {   const juce::String a (argv[i]), id = a.upToFirstOccurrenceOf ("=", false, false); const float v = a.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (id == "play") play = v; else if (id == "meters") meters = v > 0.5f; else if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }
    p.prepareToPlay (48000, 512);
    {   juce::Random r (7); juce::MidiBuffer m; float lp = 0;
        for (int b = 0; b < (int) (play * 48000 / 512); ++b)
        {   juce::AudioBuffer<float> buf (p.getTotalNumInputChannels(), 512); buf.clear();
            for (int i = 0; i < 512; ++i) { lp += 0.2f * ((r.nextFloat() * 2 - 1) * 0.4f - lp); buf.setSample (0, i, lp); if (buf.getNumChannels() > 1) buf.setSample (1, i, 0.8f * lp + 0.1f * (r.nextFloat() * 2 - 1)); }
            p.processBlock (buf, m); } }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);        // (the timers lay everything out)
    if (meters)
    {   // click the METERS tab, wherever it is
        std::function<bool (juce::Component&)> click = [&] (juce::Component& c)
        {   if (auto* b = dynamic_cast<juce::Button*> (&c)) if (b->getButtonText() == "METERS") { b->triggerClick(); return true; }
            for (auto* k : c.getChildren()) if (click (*k)) return true;
            return false; };
        click (*ed); juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
    }
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    juce::Component* target = ed.get();
    if (meters)
    {   // the METERS drawer on its own (760 x 552), without what lies over it when nothing has been learned yet
        std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
        {   if (&c != ed.get() && c.isVisible() && c.getWidth() == 760 && c.getHeight() == 552) return &c;
            for (auto* k : c.getChildren()) if (auto* f = find (*k)) return f;
            return nullptr; };
        if (auto* d = find (*ed)) target = d;
    }
    auto img = target->createComponentSnapshot (target->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d\n", argv[1], img.getWidth(), img.getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
