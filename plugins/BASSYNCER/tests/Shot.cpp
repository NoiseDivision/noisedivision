// BassyncerShot out.png width [id=value ...]: the BASSYNCER window as a PNG, this many pixels wide, with these parameters set
// (for the website's pictures). Example: BassyncerShot focus.png 1600 preset=Master_Tight play=12 (underscores for spaces)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("BassyncerShot out.png width [id=value ...]\n"); return 1; }
    BassyncerProcessor p;
    double play = 0;     // play=seconds: noise through the plugin first, so its meters read something
    for (int i = 3; i < argc; ++i)
    {   const juce::String a (argv[i]), id = a.upToFirstOccurrenceOf ("=", false, false); const float v = a.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (id == "preset") { p.loadPreset (a.fromFirstOccurrenceOf ("=", false, false).replaceCharacter ('_', ' ')); continue; }
        if (id == "play") play = v; else if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }
    p.prepareToPlay (48000, 512);
    {   juce::Random r (7); juce::MidiBuffer m; float lp = 0;
        for (int b = 0; b < (int) (play * 48000 / 512); ++b)
        {   juce::AudioBuffer<float> buf (p.getTotalNumInputChannels(), 512); buf.clear();
            for (int i = 0; i < 512; ++i) { lp += 0.2f * ((r.nextFloat() * 2 - 1) * 0.4f - lp); buf.setSample (0, i, lp); if (buf.getNumChannels() > 1) buf.setSample (1, i, 0.8f * lp + 0.1f * (r.nextFloat() * 2 - 1)); }
            p.processBlock (buf, m); } }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);        // (the timers lay everything out)
    const float scale = (float) juce::String (argv[2]).getIntValue() / (float) ed->getWidth();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::PNGImageFormat png; const juce::File f (argv[1]); f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
    std::printf ("%s %dx%d\n", argv[1], img.getWidth(), img.getHeight());
    ed.reset(); p.releaseResources();
    return 0;
}
