// Shot outDir : renders the RECALL window to PNGs with a plucked test sound running through it
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 1;
    const juce::File out (argv[1]); out.createDirectory();
    RecallProcessor p; p.prepareToPlay (48000.0, 512); juce::MidiBuffer m; int pos = 0;
    auto feed = [&] (double secs) { for (int n = (int) (secs * 48000 / 512); n > 0; --n) { juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i) { const int k = (pos + i) % 24000; const float x = 0.5f * std::exp (-k / 2600.0f) * (std::sin (k * 0.045f) + 0.4f * std::sin (k * 0.136f)); b.setSample (0, i, x); b.setSample (1, i, x); }
        pos += 512; p.processBlock (b, m); } };
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* re = dynamic_cast<RecallEditor*> (ed.get()); if (re == nullptr) return 2; auto* ui = &re->content();
    auto shot = [&] (const juce::String& name)
    {
        pos = 0; feed (0.06); ui->refreshNow(); feed (1.0); ui->refreshNow();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    {   // the preset selector: one submenu a job, every factory preset in exactly one of them, short names inside
        int items = 0, subs = 0; juce::String line;
        for (juce::PopupMenu::MenuItemIterator it (*ui->presetMenu(), false); it.next();)
        {
            auto& item = it.getItem(); if (item.isSeparator) continue;
            if (item.subMenu == nullptr) { ++items; line << item.text << " | "; continue; }
            ++subs; int n = 0; juce::String first; for (juce::PopupMenu::MenuItemIterator in (*item.subMenu, false); in.next();) { if (n++ == 0) first = recall_ui::Look::shortPresetName (in.getItem().text); ++items; }
            line << item.text << " (" << n << ", first: " << first << ") | ";
        }
        std::printf ("preset menu: %d presets in %d groups: %s\n", items, subs, line.toRawUTF8());
        p.applyPreset (4); ui->refreshNow(); std::printf ("box shows: %s\n", ui->presetText().toRawUTF8());
        // the arrows: on from VOCAL: SLAP is the next in the menu; back from DEFAULT wraps to the last; all the way round comes back
        ui->stepPresetForTest (1); ui->refreshNow(); const auto next = p.presetName();
        p.applyPreset (0); ui->refreshNow(); ui->stepPresetForTest (-1); ui->refreshNow(); const auto last = p.presetName();
        p.applyPreset (0); ui->refreshNow(); int steps = 0; do { ui->stepPresetForTest (1); ui->refreshNow(); ++steps; } while (p.presetIndex() != 0 && steps < 200);
        std::printf ("arrows: after VOCAL: SLAP comes %s; before DEFAULT comes %s; %d steps round\n", next.toRawUTF8(), last.toRawUTF8(), steps);
    }
    p.applyPreset (0); shot ("clean");
    p.applyPreset (1); shot ("loop-throw");
    p.applyPreset (8); shot ("bucket");
    p.applyPreset (15); shot ("swing-pingpong");
    p.applyPreset (21); shot ("dust");
    p.applyPreset (22); shot ("diffuse");
    p.applyPreset (14); p.setParam ("style", 5); shot ("rack");
    p.applyPreset (12); shot ("ensemble");
    p.applyPreset (15); ui->setDrawer (true); ui->onDrawer(); shot ("drawer");
    ui->setHelp (true, &ui->tapButton()); shot ("help"); ui->setHelp (false);
    {   // INSPECT: capture, shape three repeats, play the third
        p.applyPreset (1); p.setParam ("throw", 0.0f); ui->setDrawer (false); ui->onDrawer(); pos = 0; feed (0.4); ui->setInspect (true); feed (0.05);
        p.setParam ("r2gain", -9.0f); p.setParam ("r3pan", -70.0f); p.setParam ("r3gain", 4.0f); p.setParam ("r4mute", 1.0f); p.setParam ("r5pan", 60.0f);
        p.engine.audHold.store (true); p.engine.audition (3); feed (0.1); ui->refreshNow();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f); juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile ("inspect.png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        p.engine.audHold.store (false); ui->setInspect (false);
    }
    return 0;
}
