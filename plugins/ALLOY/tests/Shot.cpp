// Shot <music file> <folder>: pictures of ALLOY's window for the website (PNG, 2x).
//   hero.png: a preset on the music; find.png: FIND on the music, with a ring notch from its surest mark;
//   analog / lin / dyn / mid-side / iron / valve .png: the gallery, on a harmonic test tone (55 Hz and its overtones).
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

static void setP (AlloyProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static void save (juce::Component& c, const juce::File& f, float width)
{
    const float scale = width / (float) c.getWidth();      // (the window opens at its default size; the picture is this wide)
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream os (f); png.writeImageToStream (img, os);
}
static juce::AudioBuffer<float> readFile (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); sr = r->sampleRate; return b;
}
static void feed (AlloyProcessor& p, const juce::AudioBuffer<float>& x, int from, int len, bool realtimeish = false)
{
    juce::MidiBuffer m; juce::AudioBuffer<float> buf (2, 512);
    for (int i = from; i < from + len && i < x.getNumSamples(); i += 512)
    {
        const int n = std::min (512, x.getNumSamples() - i); buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, x, c, i, n);
        p.processBlock (buf, m);
        if (realtimeish) while (p.findBacklog() > 60000) juce::Thread::sleep (1);      // (faster than real time: wait for FIND)
    }
}
static juce::AudioBuffer<float> tone (double sr, double secs)
{
    juce::AudioBuffer<float> b (2, (int) (sr * secs)); juce::Random r (9);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        double v = 0; for (int h = 1; 55.0 * h < 3000.0; ++h) v += std::sin (6.283185307179586 * 55.0 * h * i / sr + h * 0.7) / std::pow ((double) h, 0.8);
        const float s = (float) (0.06 * v) + 0.0005f * (r.nextFloat() - 0.5f); b.setSample (0, i, s); b.setSample (1, i, s);
    }
    return b;
}
// the editor, its window painted after the timers have run on the sound fed so far
static void shoot (AlloyProcessor& p, const std::function<void()>& before, const juce::AudioBuffer<float>& x, int from, int len, const juce::File& f, float scale)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (before) before();
    // the analyzer reads the last 8192 samples; let the meters and the spectrum settle on the last second
    feed (p, x, from, len - 48000); for (int k = 0; k < 30; ++k) { feed (p, x, from + len - 48000 + k * 1600, 1600); pump (30); }
    save (*ed, f, scale);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; if (argc < 3) return 1;
    double sr = 48000; const auto music = readFile (juce::File (argv[1]), sr); const juce::File out (argv[2]); out.createDirectory();
    const float heroScale = 2200.0f, galScale = 1600.0f;      // picture widths
    const int start = (int) (std::min (60.0, 0.35 * music.getNumSamples() / sr) * sr);

    {   // hero: a preset on the music
        AlloyProcessor p; p.prepareToPlay (sr, 512);
        p.presets.load (juce::String::fromUTF8 ("BRITISH CHANNEL \xc2\xb7 VOCAL"));
        shoot (p, {}, music, start, (int) (8 * sr), out.getChildFile ("hero.png"), heroScale);
    }
    for (int pass = 0; pass < 2; ++pass)
    {   // FIND: the whole song heard, a ring notch on the surest mark (pass 1: the manual's overview, on a preset)
        AlloyProcessor p; p.prepareToPlay (sr, 512);
        if (pass == 1) p.presets.load (juce::String::fromUTF8 ("BRITISH CHANNEL \xc2\xb7 VOCAL"));
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* ui = dynamic_cast<AlloyEditor*> (ed.get()); juce::ignoreUnused (ui);
        p.setFinding (true); pump (100);
        feed (p, music, 0, music.getNumSamples(), true); p.findNow(); pump (100);
        auto marks = Analyzer::pickMarks (p.exhibits());
        std::printf ("FIND: %d marks\n", (int) marks.size()); for (auto& e : marks) std::printf ("  %.0f Hz %.0f %% (cut %.1f dB, Q %.1f)\n", e.freq, e.confidence * 100, e.cutDb, e.q);
        if (! marks.empty())
        {
            const auto& e = marks.front();
            int k = 1; while (k < 4 && p.apvts.getRawParameterValue ("n" + juce::String (k) + "on")->load() > 0.5f) ++k;
            const juce::String i (k);
            setP (p, "n" + i + "f", (float) e.freq); setP (p, "n" + i + "g", -juce::jlimit (2.0f, verdict::maxDepthAt (e.freq), e.cutDb > 0 ? e.cutDb : 6.0f));
            setP (p, "n" + i + "q", juce::jlimit (4.0f, juce::jmin (24.0f, verdict::maxQAt (e.freq)), e.q > 0 ? e.q : 12.0f)); setP (p, "n" + i + "ring", 1); setP (p, "n" + i + "on", 1);
        }
        ed.reset();
        if (pass == 1) { shoot (p, {}, music, start, (int) (8 * sr), out.getChildFile ("overview.png"), 1800.0f); continue; }
        shoot (p, {}, music, start, (int) (8 * sr), out.getChildFile ("find.png"), galScale);
    }
    const auto t = tone (sr, 4.0);
    struct G { const char* name; std::vector<std::pair<const char*, float>> set; };
    const std::vector<G> gallery {
        { "analog", {} },
        { "lin", { { "lin1", 1 }, { "lin2", 1 } } },
        { "dyn", { { "dyn1", 1 }, { "dyn2", 1 } } },
        { "mid-side", { { "ms1", 1 }, { "ms3", 2 } } },
        { "iron", { { "circuit", 0 }, { "drive", 55 } } },
        { "valve", { { "circuit", 1 }, { "drive", 55 } } },
    };
    for (auto& g : gallery)
    {
        AlloyProcessor p; p.prepareToPlay (sr, 512); p.presets.load ("INIT");
        for (auto& [id, v] : std::vector<std::pair<const char*, float>> { { "lowFreq", 2 }, { "lowBoost", 4 }, { "lowAtten", 2 }, { "lmFreq", 400 }, { "lmGain", -3 }, { "hmFreq", 3000 }, { "hmGain", 2.5f }, { "airFreq", 3 }, { "airBoost", 4 } }) setP (p, id, v);
        for (auto& [id, v] : g.set) setP (p, id, v);
        p.updateFirNow();
        shoot (p, {}, t, 0, t.getNumSamples(), out.getChildFile (juce::String (g.name) + ".png"), galScale);
    }
    return 0;
}
