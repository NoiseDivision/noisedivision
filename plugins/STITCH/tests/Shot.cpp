// Pictures of STITCH's window: Shot <folder>
#include "PluginEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/stitchshots")); out.createDirectory();
    const double sr = 48000;
    for (int k = 0; k < 3; ++k)   // 0 hot, 1 its help, 2 a well-limited master
    {
        StitchProcessor p; p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<StitchEditor*> (ed.get());
        // 20 seconds of music getting louder and quieter, one window frame for each 1/30 s
        unsigned h = 12345; double ph[3] = { 0, 0.3, 0.6 }; juce::MidiBuffer m; long long t0 = 0;
        for (int f = 0; f < 600; ++f)
        {
            const int nS = (int) (sr / 30); juce::AudioBuffer<float> b (2, nS);
            const double drive = k == 2 ? 0.62 + 0.12 * std::pow (std::sin (stc::kPi * f / 300.0), 2.0) : 0.9 + 1.0 * std::pow (std::sin (stc::kPi * f / 300.0), 2.0);
            for (int i = 0; i < nS; ++i)
            {
                const double t = (double) (t0 + i) / sr, kk = std::fmod (t, 0.5); double s = 0; const double fr[3] = { 110, 164.8, 220 };
                for (int v = 0; v < 3; ++v) { ph[v] += fr[v] / sr; ph[v] -= std::floor (ph[v]); s += 0.25 * (2 * ph[v] - 1); }
                const double kick = 0.9 * std::exp (-kk * 15) * std::sin (2 * stc::kPi * (48 + 80 * std::exp (-kk * 40)) * kk);
                h = h * 1664525u + 1013904223u; const double hat = (std::fmod (t + 0.25, 0.5) < 0.04 ? 0.3 : 0.03) * ((h >> 8) / 8388608.0 - 1.0);
                const float y = (float) std::clamp ((s + kick + hat) * drive, -0.999, 0.999);
                b.setSample (0, i, y); b.setSample (1, i, y * 0.98f);
            }
            t0 += nS; p.processBlock (b, m); se->ui().pullNow();
        }
        se->ui().setHelp (k == 1);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f = out.getChildFile (k == 0 ? "stitch-main.png" : k == 1 ? "stitch-help.png" : "stitch-calm.png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat png; png.writeImageToStream (img, o);
        std::printf ("%s\n", f.getFullPathName().toRawUTF8());
    }
    return 0;
}
