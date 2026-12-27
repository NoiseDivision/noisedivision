// Pictures of every screen and mode of ALLIGATER's window, with sound running. Shot <folder>
#include "Feed.h"
#include <cstdio>

static int presetNamed (const char* n) { const auto& l = ag::presets(); for (size_t i = 0; i < l.size(); ++i) if (juce::String (l[i].name) == n) return (int) i; return 0; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/alligatershots")); out.createDirectory();
    struct S { const char* file; const char* preset; int lane, band; bool light, drawer, overview; int zoom; std::vector<int> points; int tool; };
    const std::vector<S> shots {
        { "01-main-dark.png",        "ANTHEM CHOPS", 0, 0, false, false, false, 0, {}, 0 },
        { "02-main-light.png",       "ANTHEM CHOPS", 0, 0, true,  false, false, 0, {}, 0 },
        { "03-point-selected.png",   "ANTHEM CHOPS", 0, 0, false, false, false, 1, { 3 }, 0 },
        { "04-points-box.png",       "ANTHEM CHOPS", 0, 0, false, false, false, 1, { 5, 6, 7, 8 }, 0 },
        { "05-point-light.png",      "ANTHEM CHOPS", 0, 0, true,  false, false, 1, { 3 }, 0 },
        { "06-lane-duck.png",        "PUMP + CHOPS", 1, 0, false, false, false, 0, {}, 0 },
        { "07-lane-filter.png",      "FILTER WALK",  2, 0, false, false, false, 0, {}, 2 },
        { "08-lane-time.png",        "STUTTER END",  3, 0, false, false, false, 0, {}, 0 },
        { "09-lane-width.png",       "WIDE SWING",   4, 0, false, false, false, 0, {}, 0 },
        { "10-lane-crush.png",       "GRIT ACCENTS", 5, 0, false, false, false, 0, {}, 0 },
        { "11-band-high.png",        "SPLIT RHYTHM", 0, 3, false, false, false, 0, {}, 0 },
        { "12-bands-overview.png",   "SPLIT RHYTHM", 0, 0, false, false, true,  0, {}, 0 },
        { "13-bands-overview-light.png", "SPLIT RHYTHM", 0, 0, true, false, true, 0, {}, 0 },
        { "14-drawer-dark.png",      "FOLLOWED CHOPS", 0, 0, false, true, false, 0, {}, 0 },
        { "15-drawer-light.png",     "FOLLOWED CHOPS", 0, 0, true,  true, false, 0, {}, 0 },
        { "16-lane-time-light.png",  "TAPE STOP",    3, 0, true,  false, false, 0, {}, 0 },
        { "17-smooth-gate.png",      "ANTHEM CHOPS", 0, 0, false, false, false, 0, {}, 0 },
        { "18-smooth-gate-zoom.png", "ANTHEM CHOPS", 0, 0, false, false, false, 1, {}, 0 },
        { "19-smooth-filter-light.png", "FILTER WALK", 2, 0, true, false, false, 0, {}, 0 },
        { "20-preset-wobble.png",    "HALF-TIME WOBBLE", 2, 0, false, false, false, 0, {}, 0 },
        { "21-preset-kick-lows.png", "KICK CLEARS THE LOWS", 1, 1, false, false, false, 0, {}, 0 },
        { "22-preset-slow-tide-light.png", "SLOW TIDE", 0, 0, true, false, false, 0, {}, 0 } };
    for (auto& s : shots)
    {
        AlligaterProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
        p.applyPreset (presetNamed (s.preset));
        p.setPref ("light", s.light); p.setPref ("drawer", s.drawer); p.setPref ("overview", s.overview); p.setPref ("lane", s.lane); p.setPref ("band", s.band); p.setPref ("tool", s.tool);
        if (juce::String (s.file).contains ("filter")) { p.setPref ("grid", 3); }
        if (juce::String (s.file).contains ("smooth-gate")) p.setParam ("sm_0_0", 45);
        if (juce::String (s.file).contains ("smooth-filter")) p.setParam ("sm_0_2", 60);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1200, s.drawer ? 940 : 780);
        auto* ui = dynamic_cast<agui::AlligaterUI*> (ed->getChildComponent (0));
        if (ui != nullptr && s.zoom) ui->zoomTo (0.0, 1.0);
        if (ui != nullptr && ! s.points.empty()) ui->selectPoints (s.points);
        if (const char* au = std::getenv ("AG_SHOT_AUDIO"))
        {   // real music, long enough for the sound behind the curve to fill every lane's length
            const int n = 48000 * 9; std::vector<float> L ((size_t) n, 0.0f), R ((size_t) n, 0.0f);    // (raw stereo 32-bit float at 48 kHz)
            juce::MemoryBlock mb; juce::File (au).loadFileAsData (mb); const auto* f = static_cast<const float*> (mb.getData()); const int frames = (int) (mb.getSize() / 8);
            if (frames > 0) for (int i = 0; i < n; ++i) { L[(size_t) i] = 0.8f * f[2 * (i % frames)]; R[(size_t) i] = 0.8f * f[2 * (i % frames) + 1]; }
            h.ppq = 0.55; std::vector<float> sc ((size_t) n, 0.0f); run (p, h, L, R, 512, 48000, &sc); pump (400);
        }
        else { h.ppq = 2.55; auto L = saws (48000, 3), R = L; std::vector<float> sc ((size_t) 48000, 0.0f); run (p, h, L, R, 512, 48000, &sc); pump (400); }
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f = out.getChildFile (s.file); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat png; png.writeImageToStream (img, o);
        std::printf ("%s\n", s.file);
    }
    return 0;
}
