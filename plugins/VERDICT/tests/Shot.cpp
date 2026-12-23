// Shot <folder>: pictures of the window as PNG files: empty, song map and spectrum, light and dark.
#include "Feed.h"
static void save (juce::Component& c, const juce::File& f) { auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f); juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os); std::printf ("%s %dx%d\n", f.getFileName().toRawUTF8(), img.getWidth(), img.getHeight()); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; if (argc < 2) return 1; const juce::File out (argv[1]); out.createDirectory();
    VerdictProcessor p; FakeHead h; p.setPlayHead (&h); p.setDarkLook (false); p.prepareToPlay (48000, 512);
    { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); pump (200); save (*ed, out.getChildFile ("empty.png")); }
    std::vector<float> part; int from = 48000 * 20;
    if (argc > 2)
    {   // a recording: read as a bounce, then six seconds of it played for the live views
        juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[2]))); if (r == nullptr) return 2;
        h.sr = r->sampleRate; p.prepareToPlay (r->sampleRate, 512); pump (100); int v = p.verdictCount(); p.analyseFile (juce::File (argv[2])); waitVerdict (p, v, 120000); pump (300); p.pushCutsNow();
        // the website demo's settings, and six seconds from 40 % of the way in
        from = (int) std::min (r->sampleRate * 70, (double) r->lengthInSamples * 0.4); p.setParam ("line", 75); p.setParam ("balAmount", 51); p.setParam ("balEase", 100); p.setParam ("balLift", 100); p.setParam ("balLow", 0); pump (200); p.pushCutsNow();
        const int n = (int) std::min (r->sampleRate * 6, (double) (r->lengthInSamples - from)); juce::AudioBuffer<float> b ((int) r->numChannels, n); r->read (&b, 0, n, from, true, true); part.resize ((size_t) n); for (int i = 0; i < n; ++i) part[(size_t) i] = b.getSample (0, i);
    }
    else
    {
        int passing = 0; Case c = pickCase (2, 90.0, passing); std::printf ("%d pass in the direct analysis\n", passing);
        int v = p.verdictCount(); p.startHearing(); pump (100); play (p, h, c.x); p.stopHearing(); waitVerdict (p, v); pump (300); p.pushCutsNow();
        part.assign (c.x.begin() + 48000 * 20, c.x.begin() + 48000 * 26);
    }
    for (int look = 0; look < 2; ++look)
    {
        p.setDarkLook (look == 1); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* ve = dynamic_cast<VerdictEditor*> (ed.get());
        play (p, h, part, 512, from); pump (300); save (*ed, out.getChildFile (look ? "map-dark.png" : "map-light.png"));
        ve->showSpectrum (true); play (p, h, part, 512, from); pump (300); save (*ed, out.getChildFile (look ? "spectrum-dark.png" : "spectrum-light.png"));
        if (look == 0) { ve->showView (0); ve->select (0); ve->selectAlso (1); ve->selectAlso (3); pump (100); save (*ed, out.getChildFile ("several-light.png")); ve->select (0); ve->showView (2); ve->showHelp (true, { 420.0f, 606.0f }); pump (100); save (*ed, out.getChildFile ("help-light.png")); ve->showHelp (false, {}); ve->showView (0); ve->showDrawer (true); pump (100); save (*ed, out.getChildFile ("drawer-light.png")); ve->showDrawer (false); }
        if (look == 0) { ve->showView (0); ve->select (0); p.setChoice (0, 1); p.setChoice (1, 1); p.setDepth (1, 4.5f); play (p, h, part, 512, from); pump (300); save (*ed, out.getChildFile ("depth-light.png")); p.setChoice (0, 0); p.setChoice (1, 0); p.setDepth (1, -1.0f); pump (200); }
        ve->showView (2); play (p, h, part, 512, from); pump (300); save (*ed, out.getChildFile (look ? "balance-dark.png" : "balance-light.png"));
    }
    p.setDarkLook (false); return 0;
}
