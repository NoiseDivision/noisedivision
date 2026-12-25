// Shot <folder>: pictures of the window (light, dark, in use) as PNG files.
#include "PluginEditor.h"
static void save (juce::Component& c, const juce::File& f) { auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f); juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os); std::printf ("%s %dx%d\n", f.getFileName().toRawUTF8(), img.getWidth(), img.getHeight()); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; if (argc < 2) return 1; const juce::File out (argv[1]); out.createDirectory();
    for (int look = 0; look < 2; ++look)
    {
        TareProcessor p; p.setDarkLook (look == 1); p.prepareToPlay (48000, 512); juce::MidiBuffer m;
        p.setParam ("bassOn", 1); p.setParam ("bassMode", std::getenv ("TARE_SHOT_BASSMODE") != nullptr ? (float) std::atoi (std::getenv ("TARE_SHOT_BASSMODE")) : 3.0f); p.setParam ("width", 120); p.setParam ("role", 2); p.setParam ("pan", -8);
        const bool tree = std::getenv ("TARE_SHOT_TREE") != nullptr;      // BANDS with TREE, and some opposed sound in the mids for the floor to hold back
        if (tree) { p.setParam ("bassOn", 0); p.setParam ("bands", 1); p.setParam ("bw1", 50); p.setParam ("bw2", 120); p.setParam ("bw3", 100); p.setParam ("bw4", 125); p.setParam ("bw5", 25); p.setParam ("bxo2", 500); p.setParam ("bxo3", 2000); p.setParam ("bxo4", 10000); p.setParam ("width", 100); }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* te = dynamic_cast<TareEditor*> (ed.get());
        juce::Random r (3); double ph = 0;
        for (int b = 0; b < 400; ++b) { juce::AudioBuffer<float> buf (2, 512); for (int i = 0; i < 512; ++i) { ph += 2 * 3.14159265 * 180 / 48000; const float v = 0.06f * (float) std::sin (ph) + 0.03f * (r.nextFloat() - 0.5f); const float o = tree ? 0.05f * (float) std::sin (ph * 6.0) : 0.0f; buf.setSample (0, i, v * 1.15f + 0.01f * (r.nextFloat() - 0.5f) + o); buf.setSample (1, i, v); } p.processBlock (buf, m); }
        for (int k = 0; k < 40; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        save (*ed, out.getChildFile (juce::String (tree ? "tree-" : "") + (look ? "dark.png" : "light.png"))); (void) te;
    }
    TareProcessor p; p.setDarkLook (false);
    return 0;
}
