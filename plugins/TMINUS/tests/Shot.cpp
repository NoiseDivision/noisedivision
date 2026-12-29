// Shot <folder>: pictures of T-MINUS's window (PNG): each mode during the build, at zero, an empty window, and the STAGES drawer open.
#include "Feed.h"
static void save (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1600.0f / (float) c.getWidth());
    juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
}
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; if (argc < 2) return 1;
    const juce::File out (argv[1]); out.createDirectory();
    struct Pic { const char* name; double ppq; double thrust; bool playing; int open; };
    // markers at bars 33 (BUILD), 65 (EXIT) and 81 (FALL); the cursor before or just after each
    const Pic pics[] = {
        { "build", barPpq (31) + 1.0, 72, false, 0 }, { "build-zero", barPpq (33) + 1.6, 100, true, 0 },
        { "exit", barPpq (63) + 2.0, 60, false, 1 }, { "exit-zero", barPpq (65) + 2.2, 100, true, 1 },
        { "fall", barPpq (80) + 1.0, 80, false, 2 }, { "fall-zero", barPpq (81) + 1.8, 100, true, 2 },
        { "empty", 0.0, 0, false, -1 }, { "stages", barPpq (31) + 1.0, 72, false, 0 } };
    for (auto& pc : pics)
    {
        TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
        if (juce::String (pc.name) != "empty")
        {
            for (int bar : { 33, 65, 81 }) { h.ppq = barPpq (bar) + 0.3; block (p); p.setDropAtCursor (true); }
            p.setMarkerField (1, "mode", tminus::Exit); p.setMarkerField (1, "hold", 0); p.setMarkerField (1, "zero", tminus::Wash);
            p.setMarkerField (2, "mode", tminus::Fall); p.setMarkerField (2, "hold", 0); p.setMarkerField (2, "zero", tminus::Carry);
        }
        p.setOpenMarker (pc.open); p.setPref ("drawer", juce::String (pc.name) == "stages");
        if (juce::String (pc.name) == "stages") { p.setParam ("phaser", 60); p.setParam ("flanger", 45); p.setParam ("dim", 20); p.setParam ("width", -30); }   // (the newer stages shown working)
        if (auto* t = p.apvts.getParameter ("thrust")) t->setValueNotifyingHost (t->convertTo0to1 ((float) pc.thrust));
        h.ppq = pc.ppq; h.playing = pc.playing; block (p);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        pump (400);
        save (*ed, out.getChildFile (juce::String (pc.name) + ".png"));
    }
    return 0;
}
