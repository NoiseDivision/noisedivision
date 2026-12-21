// BrShot outDir : renders the BRUNT window to PNGs with a made-up drum loop running through it
#include "Common.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 1;
    const juce::File out (argv[1]); out.createDirectory(); const double sr = 48000; const auto drums = sig::drums (sr, 16);
    BruntProcessor p; p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512); int pos = 0; juce::MidiBuffer m;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<BruntEditor*> (ed.get());
    auto feed = [&] (double secs) { for (int n = (int) (secs * sr / 512); n > 0; --n) { juce::AudioBuffer<float> b (2, 512); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, drums, c, pos % (drums.getNumSamples() - 512), 512); pos += 512; p.processBlock (b, m); } };
    auto shot = [&] (const juce::String& name)
    {
        se->refresh(); auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    auto& v = se->content().hitView();
    if (argc > 2)
    {   // paint cost of one frame of the whole window, live, at 100 % and 200 %
        p.loadPreset ("KICK, MORE CLICK, LONGER BODY"); feed (4.0);
        for (float sc : { 1.0f, 2.0f })
        {
            juce::Image li (juce::Image::ARGB, (int) (880 * sc), (int) (440 * sc), true); double ms = 0; const int N = 60;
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
    shot ("waiting");
    p.loadPreset ("KICK, MORE CLICK, LONGER BODY"); feed (4.02); se->refresh(); v.setFrozen (true); shot ("kick-frozen");            // (4.02 s: the last hit is the kick at 3.625 s)
    {   // the picture follows a knob and a dot: same frozen hit, PUNCH up and the low line's body raised
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200); p.undo.beginNewTransaction(); p.setParam ("punch", 90); juce::MessageManager::getInstance()->runDispatchLoopUntil (200); p.undo.beginNewTransaction(); auto l = p.line (0); l.p[2].db = 12; l.p[3].db = 12; p.setLine (0, l); shot ("kick-frozen-changed");
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200); p.undo.undo(); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        std::printf ("undo: the low line's body is back at %.1f dB (%s)\n", p.line (0).p[2].db, std::abs (p.line (0).p[2].db - 5) < 0.01f ? "ok" : "FAIL");
    }
    p.setParam ("twoLines", 0); p.setFull (tw::start (0).high); shot ("split-off"); p.setParam ("twoLines", 1); se->refresh();          // SPLIT OFF: one line, the band buttons gone
    v.show (1); shot ("kick-low-band"); v.show (2); shot ("kick-high-band"); v.show (0);
    v.setAverage (true); se->refresh(); se->content().setDrawer (true); se->content().onDrawer(); shot ("drawer-average");
    se->content().setDark (true); shot ("dark-drawer"); se->content().setDark (false); shot ("light-again");   // the DARK switch, there and back
    return 0;
}
