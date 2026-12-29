// Pictures of WAVER's window: each effect, with sound running, and the MORE drawer open. Shot <folder>
#include "Feed.h"
#include <cstdio>

static void save (juce::Component& c, const juce::File& f)
{
    const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat png; png.writeImageToStream (img, o);
    std::printf ("%s %d x %d\n", f.getFileName().toRawUTF8(), img.getWidth(), img.getHeight());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/wavershots")); out.createDirectory();
    WaverProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
    struct S { int preset; const char* file; bool drawer; };
    // the presets by name, so the pictures follow the list
    auto find = [] (const char* n) { for (int i = 0; i < waver::kNumPresets; ++i) if (juce::String (waver::kPresets[i].name) == n) return i; return 0; };
    const S shots[] = { { find ("WIDE SUPERSAW"), "chorus.png", false }, { find ("THICK LEAD"), "hyperdim.png", false }, { find ("JET SWEEP"), "flanger.png", false },
                        { find ("SLOW SPIN"), "phaser.png", false }, { find ("GATED PAD"), "trempan.png", false }, { find ("WIDE SUPERSAW"), "drawer.png", true }, { find ("WIDE + SWIRL"), "twoeffects.png", false }, { find ("INIT"), "classic.png", false } };
    for (auto& s : shots)
    {
        p.applyPreset (s.preset); p.setPref ("drawer", s.drawer); p.setPref ("editB", juce::String (s.file) == "twoeffects.png");
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1200, s.drawer ? 966 : 780); pump (50);
        h.ppq = 132.6; auto L = saws (48000, 3), R = L; run (p, h, L, R); pump (200);
        save (*ed, out.getChildFile (s.file));
        if (juce::String (s.file) == "phaser.png")                     // the same with LOW GUARD on and off: the view follows it
            for (int on : { 1, 0 }) { p.setParam ("lowGuard", (float) on); run (p, h, L, R); pump (200); save (*ed, out.getChildFile (on ? "phaser-guard-on.png" : "phaser-guard-off.png")); }
    }
    return 0;
}
