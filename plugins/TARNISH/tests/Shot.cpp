// TarShot outDir audio.wav [bench] : renders the TARNISH window to PNGs with sound running through it
#include "Common.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) return 1;
    const juce::File out (argv[1]); out.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[2]))); if (! r) return 2;
    juce::AudioBuffer<float> in (2, (int) r->lengthInSamples); r->read (&in, 0, in.getNumSamples(), 0, true, true); if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, in.getNumSamples());
    TarnishProcessor p; Transport tp; p.setPlayHead (&tp); p.prepareToPlay (r->sampleRate, 512); int pos = 0; juce::MidiBuffer m;
    auto feed = [&] (double secs) { for (int n = (int) (secs * r->sampleRate / 512); n > 0; --n) { juce::AudioBuffer<float> b (2, 512); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, pos % (in.getNumSamples() - 512), 512); tp.pos = pos; pos += 512; p.processBlock (b, m); } };
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<TarnishEditor*> (ed.get());
    auto shot = [&] (const juce::String& name, double from)
    {
        pos = (int) (from * r->sampleRate); for (int k = 0; k < 30; ++k) { feed (1.0 / 30); se->refresh(); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    if (argc > 3)
    {   // paint cost
        p.loadPreset ("VHS RENTAL"); p.setParam ("amount", 80); pos = (int) (3.0 * r->sampleRate); feed (1.0);
        for (float sc : { 1.0f, 1.5f, 2.0f })
        {
            auto& coin = se->content().coinComponent(); juce::Image li (juce::Image::ARGB, (int) (520 * sc), (int) (414 * sc), true); const int N = 60;
            { se->refresh(); juce::Graphics g (li); g.addTransform (juce::AffineTransform::scale (sc)); coin.paintEntireComponent (g, true); }      // (builds the images)
            double paint = 0;
            for (int k = 0; k < N; ++k) { feed (1.0 / 30); se->refresh(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (li); g.addTransform (juce::AffineTransform::scale (sc)); g.reduceClipRegion (70, 16, 380, 380); coin.paintEntireComponent (g, true); paint += juce::Time::getMillisecondCounterHiRes() - t0; }
            std::printf ("scale %.1f: coin frame %.2f ms\n", sc, paint / N);
        }
        return 0;
    }
    feed (3.0);
    p.setParam ("amount", 35); shot ("cassette-35", 8.2);
    p.setParam ("amount", 100); shot ("cassette-100", 8.2);
    p.loadPreset ("DUSTY 45"); p.setParam ("amount", 70); shot ("vinyl-70", 8.2);
    p.loadPreset ("12-BIT DRUM BREAK"); p.setParam ("amount", 70); shot ("sampler-70", 8.2);
    p.loadPreset ("PHONE VOCAL"); p.setParam ("amount", 80); shot ("phone-80", 8.2);
    p.loadPreset ("TAPE ECHO THROW"); p.setParam ("amount", 80); shot ("reel-80", 8.2);
    se->content().setHelp (true); se->content().demoTip ({ 214, 640 }, se->content().takeButton()); shot ("help", 8.2); se->content().setHelp (false);
    p.loadPreset ("VHS RENTAL"); p.setParam ("amount", 60); se->content().setDrawer (true); se->content().onDrawer(); p.setParam ("tWear", 20); p.setParam ("tNoise", -10); shot ("advanced", 8.2);
    p.setPlayHead (nullptr);
    return 0;
}
