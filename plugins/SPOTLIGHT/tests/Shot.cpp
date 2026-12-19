// SpotShot outDir vocal.wav : renders the SPOTLIGHT window to PNGs with a voice running through it
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) return 1;
    const juce::File out (argv[1]); out.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[2]))); if (! r) return 2;
    juce::AudioBuffer<float> in (2, (int) r->lengthInSamples); r->read (&in, 0, in.getNumSamples(), 0, true, true); if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, in.getNumSamples());
    SpotlightProcessor p; p.prepareToPlay (r->sampleRate, 512); int pos = 0; juce::MidiBuffer m;
    auto feed = [&] (double secs) { for (int n = (int) (secs * r->sampleRate / 512); n > 0; --n) { juce::AudioBuffer<float> b (2, 512); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, pos % (in.getNumSamples() - 512), 512); pos += 512; p.processBlock (b, m); } };
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<SpotlightEditor*> (ed.get());
    auto shot = [&] (const juce::String& name, double from)
    {
        pos = (int) (from * r->sampleRate); for (int k = 0; k < 24; ++k) { feed (1.0 / 30); se->refresh(); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    if (argc > 4)
    {   // paint cost: SpotShot out vocal at bench
        p.setParam ("amount", 80); pos = (int) (3.0 * r->sampleRate);
        for (float sc : { 1.0f, 1.5f, 2.0f })
        {
            juce::Image img (juce::Image::ARGB, (int) (ed->getWidth() * sc), (int) (ed->getHeight() * sc), true);
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); const int N = 60;
            for (int k = 0; k < N; ++k) { feed (1.0 / 30); se->refresh(); juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (sc)); ed->paintEntireComponent (g, true); }
            const auto t1 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < N; ++k) { feed (1.0 / 30); }
            const auto t2 = juce::Time::getMillisecondCounterHiRes();
            auto& lens = se->content().lensComponent(); juce::Image li (juce::Image::ARGB, (int) (520 * sc), (int) (460 * sc), true);
            const auto t3 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < N; ++k) { se->refresh(); juce::Graphics g (li); g.addTransform (juce::AffineTransform::scale (sc)); g.reduceClipRegion (55, 25, 410, 410); lens.paintEntireComponent (g, true); }
            std::printf ("scale %.1f: lens frame %.2f ms\n", sc, (juce::Time::getMillisecondCounterHiRes() - t3) / N);
            std::printf ("scale %.1f: %.2f ms per full frame (audio feed %.2f ms of it)\n", sc, (t1 - t0) / N, (t2 - t1) / N);
        }
        return 0;
    }
    const double at = argc > 3 ? juce::String (argv[3]).getDoubleValue() : 2.0;
    feed (3.0);
    p.setParam ("amount", 35); shot ("main-35", at);
    p.setParam ("amount", 100); shot ("main-100", at);
    se->content().setHelp (true); se->content().demoTip ({ 250, 640 }, se->content().matchButton()); shot ("help", at); se->content().setHelp (false);
    p.loadPreset ("CHAMBER ECHO VINTAGE POP"); p.setParam ("amount", 60); se->content().setDrawer (true); se->content().onDrawer(); p.setParam ("tHeat", 20); p.setParam ("tWidth", -10); shot ("advanced", at);
    return 0;
}
