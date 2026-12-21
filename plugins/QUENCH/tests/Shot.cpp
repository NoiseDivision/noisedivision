// QnShot outDir : renders the QUENCH window to PNGs with made-up tracks running through it
#include "Common.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 1;
    const juce::File out (argv[1]); out.createDirectory(); const double sr = 48000;
    const auto drums = sig::drums (sr, 16), voice = sig::voice (sr, 16); const juce::AudioBuffer<float>* in = &voice;
    QuenchProcessor p; p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512); int pos = 0; juce::MidiBuffer m;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<QuenchEditor*> (ed.get()); se->content().crucible().still = false;
    auto feed = [&] (double secs) { for (int n = (int) (secs * sr / 512); n > 0; --n) { juce::AudioBuffer<float> b (2, 512); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, *in, c, pos % (in->getNumSamples() - 512), 512); pos += 512; p.processBlock (b, m); } };
    auto shot = [&] (const juce::String& name, double secs)
    {
        for (int k = 0; k < (int) (secs * 30); ++k) { feed (1.0 / 30); se->refresh(); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    if (argc > 2)
    {   // paint cost of one frame of the whole window
        in = &drums; p.loadPreset ("SNARE, MORE CRACK"); p.setParam ("amount", 85); feed (4.0);
        for (float sc : { 1.0f, 2.0f })
        {
            juce::Image li (juce::Image::ARGB, (int) (1000 * sc), (int) (440 * sc), true); double ms = 0; const int N = 60;
            for (int k = 0; k < N + 1; ++k) { feed (1.0 / 30); se->refresh(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (li); g.addTransform (juce::AffineTransform::scale (sc)); ed->paintEntireComponent (g, true); if (k > 0) ms += juce::Time::getMillisecondCounterHiRes() - t0; }
            std::printf ("whole window at %.0f%%: %.2f ms a frame\n", sc * 100, ms / N);
            auto& ui = se->content();                                   // and the parts that are redrawn many times a second, each on its own
            for (auto* ch : ui.getChildren()) if (ch->isVisible() && ch->getWidth() > 150 && ch->getHeight() > 60)
            {
                juce::Image ci (juce::Image::ARGB, (int) ((float) ch->getWidth() * sc) + 1, (int) ((float) ch->getHeight() * sc) + 1, true); double cm = 0;
                for (int k = 0; k < 40; ++k) { feed (1.0 / 30); se->refresh(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (ci); g.addTransform (juce::AffineTransform::scale (sc)); ch->paintEntireComponent (g, true); cm += juce::Time::getMillisecondCounterHiRes() - t0; }
                std::printf ("   a part %d x %d: %.2f ms\n", ch->getWidth(), ch->getHeight(), cm / 40);
            }
        }
        return 0;
    }
    p.loadPreset ("LEAD VOCAL, STEADY AND CLOSE"); shot ("vocal-level-62", 7.0);
    in = &drums; p.loadPreset ("SNARE, MORE CRACK"); p.setParam ("amount", 85); shot ("drums-punch-85", 7.0);
    p.loadPreset ("OVERHEADS, PEAKS TAMED"); p.setParam ("amount", 100); se->content().setDrawer (true); se->content().onDrawer(); p.takeOver (qn::Attack, 25.0f); shot ("drawer", 7.0);
    {   // UNDO: a change made by hand can be taken back
        se->content().setDrawer (false); se->content().onDrawer(); p.setParam ("amount", 40); juce::MessageManager::getInstance()->runDispatchLoopUntil (300); p.undo.beginNewTransaction();
        p.setParam ("amount", 90); juce::MessageManager::getInstance()->runDispatchLoopUntil (300); const float before = p.param ("amount"); p.undo.undo(); juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        std::printf ("undo: amount %.0f -> %.0f after UNDO (%s)\n", before, p.param ("amount"), std::abs (p.param ("amount") - 40) < 0.5f ? "ok" : "FAIL");
    }
    return 0;
}
