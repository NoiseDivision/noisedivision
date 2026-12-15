// SHEAR as a host would use it: every preset plays (finite, sane level), state round-trips, the editor opens and
// closes many times while audio runs on another thread, latency is reported when a spectral type is picked.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetManager.h"
#include "LfoShapes.h"
#include <thread>

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

static void makeBlock (juce::AudioBuffer<float>& buf, double& t, double& ph)
{
    const double fs = 48000;
    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const double beat = std::fmod (t, 0.5), f = 55.0 * (std::fmod (t, 2.0) < 1.0 ? 1.0 : 1.5);
        ph += f / fs; ph -= std::floor (ph);
        double v = 0.3 * (2 * ph - 1) + 0.5 * std::exp (-beat * 30) * std::sin (2 * juce::MathConstants<double>::pi * (50 + 200 * std::exp (-beat * 40)) * beat);
        buf.setSample (0, i, (float) v); buf.setSample (1, i, (float) (v * 0.9));
        t += 1.0 / fs;
    }
}

// --render "PRESET NAME" in.wav out.wav: runs a file through a factory preset (for listening and for bug hunts)
static int renderFile (const juce::String& preset, const juce::File& in, const juce::File& out, const juce::String& overrides = {})
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (in));
    if (rd == nullptr) { std::printf ("cannot read %s\n", in.getFullPathName().toRawUTF8()); return 1; }
    const int N = (int) rd->lengthInSamples;
    juce::AudioBuffer<float> x (2, N); rd->read (&x, 0, N, 0, true, true);
    ShearProcessor p;
    p.setPlayConfigDetails (2, 2, rd->sampleRate, 512);
    p.prepareToPlay (rd->sampleRate, 512);
    if (preset.isNotEmpty()) p.presets->load (preset);
    // overrides: "id=value,id=value" in the parameter's own units
    if (overrides.contains ("noroutes")) for (int src = 0; src < shr::kSources; ++src) p.removeSource (src);
    // only=k: slice k alone, over the whole sound (no split): the reference for split artefacts
    if (overrides.contains ("only="))
    {
        const int k = overrides.fromFirstOccurrenceOf ("only=", false, false).getIntValue();
        auto d = p.getSlice (k); d.solo = d.mute = false;
        p.setSlice (0, d, true);
        auto set = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("slices", 1); set ("axis", 0);
    }
    for (auto& kv : juce::StringArray::fromTokens (overrides, ",", ""))
        if (kv.startsWith ("only=") || kv == "noroutes") continue;
        else if (auto* q = p.apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false).trim()))
            q->setValueNotifyingHost (q->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> y (2, N + 8192); y.clear();
    juce::AudioBuffer<float> b (2, 512);
    for (int st = 0; st < N + 8192; st += 512)
    {
        b.clear();
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512 && st + i < N; ++i) b.setSample (c, i, x.getSample (c, st + i));
        p.processBlock (b, midi);
        if (std::getenv ("SHEAR_DEBUG_CAR") != nullptr && st > 155000 && st < 162000) std::printf ("t %.4f carrier %.1f Hz\n", st / rd->sampleRate, p.engine.carrierHz.load());
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512 && st + i < y.getNumSamples(); ++i) y.setSample (c, st + i, b.getSample (c, i));
    }
    const int lat = p.getLatencySamples();
    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (new juce::FileOutputStream (out), rd->sampleRate, 2, 32, {}, 0));
    wr->writeFromAudioSampleBuffer (y, lat, N);
    std::printf ("rendered %s through %s (latency %d)\n", out.getFullPathName().toRawUTF8(), preset.toRawUTF8(), lat);
    return 0;
}

static void stressRun (ShearProcessor& p)
{
    // a user racing through presets, modes and slice counts with the editor open and audio running (the crash hunt)
    {
        std::atomic<bool> run { true };
        std::atomic<int> blocks { 0 };
        std::thread audio ([&] { juce::AudioBuffer<float> b2 (2, 256); juce::MidiBuffer m2; double t2 = 0, p2 = 0; while (run) { makeBlock (b2, t2, p2); p.processBlock (b2, m2); ++blocks; std::this_thread::sleep_for (std::chrono::microseconds (300)); } });
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setVisible (true);
        const auto names = PresetManager::getFactoryNames();
        juce::Random rnd (std::getenv ("SHEAR_SEED") != nullptr ? juce::String (std::getenv ("SHEAR_SEED")).getLargeIntValue() : 1234);
        auto setP = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const int iters = std::getenv ("SHEAR_STRESS") != nullptr ? juce::String (std::getenv ("SHEAR_STRESS")).getIntValue() : 400;
        for (int k = 0; k < iters; ++k)
        {
            // half the time: a click (or a drag, or a right-click) somewhere in the window, like a hurried user
            if (rnd.nextBool())
            {
                std::vector<juce::Component*> all;
                std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) if (ch->isShowing()) { all.push_back (ch); walk (*ch); } };
                walk (*ed);
                if (! all.empty())
                {
                    auto* c = all[(size_t) rnd.nextInt ((int) all.size())];
                    const bool isPreset = dynamic_cast<PresetBox*> (c) != nullptr;
                    const float w = (float) c->getWidth(), h = (float) c->getHeight();
                    if (w > 2 && h > 2)
                    {
                        float x = rnd.nextFloat() * w; const float y = rnd.nextFloat() * h;
                        if (isPreset) x = rnd.nextBool() ? 8.0f : w - 8.0f;   // the arrows (the middle opens a list, the save a dialog)
                        const bool right = ! isPreset && rnd.nextInt (6) == 0;
                        auto src = juce::Desktop::getInstance().getMainMouseSource();
                        const auto mods = right ? juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier) : juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
                        auto ev = [&] (juce::Point<float> at, bool dragged) { return juce::MouseEvent (src, at, mods, 1.0f, 0, 0, 0, 0, c, c, juce::Time::getCurrentTime(), { x, y }, juce::Time::getCurrentTime(), 1, dragged); };
                        c->mouseDown (ev ({ x, y }, false));
                        if (rnd.nextBool()) c->mouseDrag (ev ({ x + rnd.nextFloat() * 40 - 20, y + rnd.nextFloat() * 60 - 30 }, true));
                        c->mouseUp (ev ({ x, y }, false));
                    }
                }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (rnd.nextInt (3) == 0 ? 30 : 3);
                if (rnd.nextInt (3) == 0) juce::PopupMenu::dismissAllActiveMenus();
                continue;
            }
            switch (rnd.nextInt (8))
            {
                case 0: case 1: case 2: p.presets->load (names[rnd.nextInt (names.size())]); break;
                case 3: setP ("axis", (float) rnd.nextInt (5)); break;
                case 4: p.setSliceCount (1 + rnd.nextInt (4)); break;
                case 5: p.switchAB (rnd.nextInt (2)); break;
                case 6: p.undo.undo(); break;
                default: p.setSelectedSlice (rnd.nextInt (5)); break;
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (rnd.nextInt (3) == 0 ? 40 : 4);
            if (k % 25 == 0) { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::ignoreUnused (img); }
        }
        ed.reset();
        run = false; audio.join();
        check (blocks.load() > 100, "racing through presets, modes and slice counts with the editor open: no crash");
    }
}

int main (int argc, char** argv)
{
    if ((argc == 5 || argc == 6) && juce::String (argv[1]) == "--render")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        return renderFile (juce::String::fromUTF8 (argv[2]), juce::File (argv[3]), juce::File (argv[4]), argc == 6 ? juce::String (argv[5]) : juce::String());
    }
    // --render-list file.txt in.wav outdir: many renders in one go, one per line: name|preset|overrides
    if (argc == 5 && juce::String (argv[1]) == "--render-list")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        for (auto& line : juce::StringArray::fromLines (juce::File (argv[2]).loadFileAsString()))
        {
            if (line.trim().isEmpty()) continue;
            auto parts = juce::StringArray::fromTokens (line, "|", "");
            while (parts.size() < 3) parts.add ({});
            renderFile (parts[1], juce::File (argv[3]), juce::File (argv[4]).getChildFile (parts[0] + ".wav"), parts[2]);
        }
        return 0;
    }
    setvbuf (stdout, nullptr, _IONBF, 0);
    if (std::getenv ("SHEAR_STRESS_ONLY") != nullptr)
    {
        juce::ScopedJuceInitialiser_GUI g0;
        ShearProcessor q; q.setPlayConfigDetails (2, 2, 48000, 512); q.prepareToPlay (48000, 512);
        stressRun (q);
        std::printf (fails == 0 ? "ALL OK\n" : "FAILED\n");
        return fails == 0 ? 0 : 1;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    ShearProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    double t = 0, ph = 0;

    // every preset
    const int fromK = std::getenv ("SHEAR_FROM") != nullptr ? std::atoi (std::getenv ("SHEAR_FROM")) : 0;
    int kName = -1;
    for (auto& name : PresetManager::getFactoryNames())
    {
        if (++kName < fromK) continue;
        p.presets->load (name);
        double eIn = 0, eOut = 0; bool finite = true; float pk = 0;
        for (int b = 0; b < 400; ++b)
        {
            makeBlock (buf, t, ph);
            if (b >= 100) for (int i = 0; i < 512; ++i) eIn += buf.getSample (0, i) * buf.getSample (0, i);
            p.processBlock (buf, midi);
            if (b >= 100) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (0, i); finite &= std::isfinite (v); eOut += v * v; pk = std::max (pk, std::abs (v)); }
        }
        const double db = 10 * std::log10 (eOut / eIn + 1e-20);
        check (finite && pk <= 1.0f && std::abs (db) < 9.0, "preset " + name + "  level " + juce::String (db, 1) + " dB, peak " + juce::String (pk, 2) + ", latency " + juce::String (p.getLatencySamples()));
    }

    // every DRUMS preset is on LOW LATENCY: a few samples at most
    {
        int worst = 0; juce::String who;
        for (auto& nm : PresetManager::getFactoryNames())
        {
            if (! nm.startsWith ("DRUMS")) continue;
            p.presets->load (nm); p.processBlock (buf, midi);
            if (p.getLatencySamples() > worst) { worst = p.getLatencySamples(); who = nm; }
        }
        check (worst <= 8, "DRUMS presets: latency at most " + juce::String (worst) + " samples " + who);
    }
    // a bypassed route stays (saved, undoable) but moves nothing
    {
        p.presets->load ("INIT");
        p.setRoute (shr::kMacroFirst, "drive1", 1.0f);
        p.setRouteBypass (shr::kMacroFirst, "drive1", true);
        const bool kept = p.routesFor ("drive1").size() == 1 && p.routesFor ("drive1")[0].bypass;
        juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool saved = p.routesFor ("drive1").size() == 1 && p.routesFor ("drive1")[0].bypass;
        p.setRouteBypass (shr::kMacroFirst, {}, false);
        const bool back = ! p.routesFor ("drive1")[0].bypass;
        p.removeSource (shr::kMacroFirst);
        check (kept && saved && back && p.routesFor ("drive1").empty(), "route bypass: kept, saved, enabled again, removed with its source");
    }
    // latency follows the types
    p.presets->load ("INIT");
    for (int b = 0; b < 4; ++b) { makeBlock (buf, t, ph); p.processBlock (buf, midi); }
    const int l0 = p.getLatencySamples();
    p.presets->load (juce::String::fromUTF8 ("TEXTURE \xc2\xb7 TONE HARMONICS"));
    for (int b = 0; b < 4; ++b) { makeBlock (buf, t, ph); p.processBlock (buf, midi); }
    check (p.getLatencySamples() > l0, "latency rises with a spectral split: " + juce::String (l0) + " -> " + juce::String (p.getLatencySamples()));

    // state round trip
    {
        p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 VOWEL TALK"));
        juce::MemoryBlock mb; p.getStateInformation (mb);
        p.presets->load ("INIT");
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        check (p.presets->getCurrentName().contains ("VOWEL TALK") && p.routesFor ("morph").size() == 1 && std::abs (p.routesFor ("morph")[0].depth - 0.7f) < 0.001f && p.getShape (0).name == "SINE",
               "state round trip (with the LFO route and shape)");
        // A/B keeps LFO routes apart
        p.switchAB (1); p.presets->load ("INIT"); const bool bEmpty = p.getRoutes().empty();
        p.switchAB (0); check (bEmpty && p.routesFor ("morph").size() == 1, "A/B: each side keeps its own LFO routes");
    }

    // BAND: more slices -> clean bands come in at the low end, the others keep sound, range and modulation
    {
        auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (250); };
        p.presets->load ("INIT"); settle();
        auto raw = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
        auto setv = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        setv ("axis", (float) shr::Band); setv ("slices", 3); setv ("xo1", 150); setv ("xo2", 1000); setv ("xo3", 5000);
        setv ("type1", shr::Tube); setv ("drive1", 7); setv ("type2", shr::Triode); setv ("drive2", 12); setv ("type3", shr::SoftClip); setv ("drive3", 20);
        p.setRoute (0, "drive3", 0.4f); setv ("fSlice", 2); settle();
        p.setSliceCount (4); settle();
        const bool up = (int) raw ("slices") == 4 && (int) raw ("type1") == shr::Clean && raw ("drive1") < 0.01f
                     && (int) raw ("type2") == shr::Tube && (int) raw ("type3") == shr::Triode && (int) raw ("type4") == shr::SoftClip
                     && std::abs (raw ("drive4") - 20) < 0.01f && p.routesFor ("drive4").size() == 1 && p.routesFor ("drive3").empty()
                     && std::abs (raw ("xo2") - 150) < 0.5f && std::abs (raw ("xo3") - 1000) < 0.5f && raw ("xo1") < 150 && (int) raw ("fSlice") == 3;
        std::printf ("  3->4: types %d %d %d %d  xo %.0f %.0f %.0f  fSlice %d\n", (int) raw ("type1"), (int) raw ("type2"), (int) raw ("type3"), (int) raw ("type4"), raw ("xo1"), raw ("xo2"), raw ("xo3"), (int) raw ("fSlice"));
        check (up, "BAND 3 -> 4: a clean band comes in below, the others keep their sound, cuts and LFO");
        p.setSliceCount (3); settle();
        const bool down = (int) raw ("type1") == shr::Tube && (int) raw ("type3") == shr::SoftClip && std::abs (raw ("xo1") - 150) < 0.5f
                       && std::abs (raw ("xo2") - 1000) < 0.5f && p.routesFor ("drive3").size() == 1;
        check (down, "BAND 4 -> 3: the lowest band goes, the rest are back as they were");
        p.undo.undo(); settle();
        check ((int) raw ("slices") == 4 && (int) raw ("type4") == shr::SoftClip, "BAND count change is one undo step");
        p.setSliceCount (3); settle();
        p.copySliceTo (2, 0); settle();
        const bool cp = (int) raw ("type1") == shr::SoftClip && std::abs (raw ("drive1") - 20) < 0.01f && p.routesFor ("drive1").size() == 1;
        p.swapSlices (0, 1); settle();
        const bool sw = (int) raw ("type1") == shr::Triode && (int) raw ("type2") == shr::SoftClip;
        check (cp && sw, "slice copy (with its LFO) and swap");
        p.setSliceCount (1); settle();
        check ((int) raw ("type1") == shr::SoftClip && (int) raw ("slices") == 1, "BAND 3 -> 1 keeps the top band");
        p.setSliceCount (2); settle();
        check ((int) raw ("type1") == shr::Clean && (int) raw ("type2") == shr::SoftClip && std::abs (raw ("xo1") - 120) < 0.5f, "BAND 1 -> 2: clean low band under 120 Hz");
    }

    // undo / redo: a knob, a route, a curve, a randomize, a preset
    {
        p.presets->load ("INIT");
        p.undo.clearUndoHistory();
        auto* d2 = p.apvts.getParameter ("drive2");
        const float before = d2->getValue();
        auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (250); };
        settle();
        p.undo.beginNewTransaction(); d2->beginChangeGesture(); d2->setValueNotifyingHost (0.9f); d2->endChangeGesture(); settle();
        const bool setOk = std::abs (d2->getValue() - 0.9f) < 0.001f;
        p.undo.beginNewTransaction(); p.setRoute (4, "cutoff", 0.4f); settle();
        auto cur = lfo::curveShape ("FOLD"); p.undo.beginNewTransaction(); p.setCurve (1, cur); settle();
        p.randomize (ShearProcessor::RandAll); settle();
        const bool changed = setOk;
        for (int k = 0; k < 4; ++k) { p.undo.undo(); settle(); }
        const bool back = std::abs (d2->getValue() - before) < 0.001f && p.routesFor ("cutoff").empty() && p.getCurve (1).name == "SOFT S";
        p.undo.redo(); settle(); p.undo.redo(); settle();
        const bool again = std::abs (d2->getValue() - 0.9f) < 0.001f && p.routesFor ("cutoff").size() == 1;
        std::printf ("  changed %d back %d again %d  drive %.3f/%.3f routes %d curve %s\n", (int) changed, (int) back, (int) again, d2->getValue(), before, (int) p.routesFor ("cutoff").size(), p.getCurve (1).name.toRawUTF8());
        check (changed && back && again, "undo / redo: knob, ENV route, DRAW curve, randomize");
        // randomize many times: always plays finite and not silent
        bool ok = true;
        for (int k = 0; k < 40; ++k)
        {
            p.randomize (k % 5);
            double e = 0;
            for (int b = 0; b < 60; ++b) { makeBlock (buf, t, ph); p.processBlock (buf, midi); for (int i = 0; i < 512; ++i) { const float v = buf.getSample (0, i); ok &= std::isfinite (v) && std::abs (v) <= 1.0f; e += v * v; } }
            ok &= e > 0.01;
        }
        check (ok, "40 randomizes: all finite, no overs, never silent");
    }

    // the sidechain bus: enabled by the host, its sound used as the carrier
    {
        ShearProcessor q;
        auto layout = q.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        const bool set = q.setBusesLayout (layout);
        q.setRateAndBufferSizeDetails (48000, 512);
        q.prepareToPlay (48000, 512);
        q.presets->load (juce::String::fromUTF8 ("FX \xc2\xb7 SIDECHAIN DUCK DIRT"));
        juce::AudioBuffer<float> b4 (4, 512); juce::MidiBuffer mm; double t4 = 0, p4 = 0;
        double eOut = 0; bool finite = true;
        for (int b = 0; b < 200; ++b)
        {
            juce::AudioBuffer<float> main (2, 512); makeBlock (main, t4, p4);
            for (int c = 0; c < 2; ++c) b4.copyFrom (c, 0, main, c, 0, 512);
            for (int i = 0; i < 512; ++i) { const float sc = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 300.0 * (b * 512 + i) / 48000.0); b4.setSample (2, i, sc); b4.setSample (3, i, sc); }
            q.processBlock (b4, mm);
            if (b > 50) for (int i = 0; i < 512; ++i) { finite &= std::isfinite (b4.getSample (0, i)); eOut += b4.getSample (0, i) * b4.getSample (0, i); }
        }
        std::printf ("  set %d finite %d energy %.2f side %d inputs %d\n", (int) set, (int) finite, eOut, (int) q.engine.sideActive.load(), q.getTotalNumInputChannels());
        check (set && finite && eOut > 1.0 && q.engine.sideActive.load(), "sidechain enabled: its sound runs the ring mod");
    }

    // the editor opens and closes while audio runs
    {
        std::atomic<bool> run { true };
        std::thread audio ([&] { juce::AudioBuffer<float> b2 (2, 512); juce::MidiBuffer m2; double t2 = 0, p2 = 0; while (run) { makeBlock (b2, t2, p2); p.processBlock (b2, m2); std::this_thread::sleep_for (std::chrono::milliseconds (2)); } });
        bool ok = true;
        for (int k = 0; k < 25; ++k)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setVisible (true);
            if (k % 5 == 0) ed->setSize (ed->getWidth() * 3 / 2, ed->getHeight() * 3 / 2);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            ok &= img.isValid();
            ed.reset();
        }
        run = false; audio.join();
        check (ok, "editor opened and closed 25 times with audio running");
    }

    // two SHEAR windows open at once (two instances, or the same one twice): each must keep its slice panels in step
    {
        ShearProcessor pa, pb;
        for (auto* q : { &pa, &pb }) { q->setPlayConfigDetails (2, 2, 48000, 512); q->prepareToPlay (48000, 512); }
        std::unique_ptr<juce::AudioProcessorEditor> ea (pa.createEditor()), eb (pb.createEditor());
        ea->setVisible (true); eb->setVisible (true);
        auto panels = [] (juce::Component& ed) { int k = 0; std::function<void (juce::Component&)> w = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (dynamic_cast<SlicePanel*> (ch) != nullptr && ch->isVisible()) ++k; w (*ch); } }; w (ed); return k; };
        bool ok = true;
        for (int n : { 3, 1, 4, 2, 3 })
        {
            pa.setSliceCount (n); pb.setSliceCount (5 - n > 0 ? 5 - n : 1);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
            const int wa = n, wb = 5 - n > 0 ? 5 - n : 1;
            const int ga = panels (*ea), gb = panels (*eb);
            if (ga != wa || gb != wb) { ok = false; std::printf ("  slices %d / %d: panels shown %d / %d\n", wa, wb, ga, gb); }
        }
        ea.reset(); eb.reset();
        check (ok, "two windows open: each one's slice panels follow its slice count");
    }
    stressRun (p);
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
