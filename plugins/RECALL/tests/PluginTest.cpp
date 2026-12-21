// PluginTest: the plugin as a host sees it. State, bypass, block sizes, mono, bad input, every preset.
#include "PluginProcessor.h"
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }
static float sig (int i) { const int k = i % 19200; return 0.4f * std::exp (-k / 2400.0f) * std::sin (k * 0.05f); }
static juce::AudioBuffer<float> render (RecallProcessor& p, int total, int block, int channels = 2)
{
    juce::AudioBuffer<float> out (channels, total); juce::MidiBuffer m;
    for (int o = 0; o < total; o += block) { const int n = juce::jmin (block, total - o); juce::AudioBuffer<float> b (channels, n); for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, sig (o + i)); p.processBlock (b, m); for (int c = 0; c < channels; ++c) out.copyFrom (c, o, b, c, 0, n); }
    return out;
}
static double diff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) { double d = 0; for (int c = 0; c < a.getNumChannels(); ++c) for (int i = 0; i < a.getNumSamples(); ++i) d = juce::jmax (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return d; }
int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("RECALL plugin test\n");
    {   // block sizes: the same sound whatever the host's block (CLEAN and RACK have nothing random in them)
        for (int style : { 0, 5 }) { RecallProcessor a, b; a.setParam ("style", (float) style); b.setParam ("style", (float) style); a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 64);
            const auto x = render (a, 96000, 512), y = render (b, 96000, 37); check (diff (x, y) < 1.0e-4, juce::String ("block size 512 against 37, ") + recall::kStyleNames[style] + ": largest difference " + juce::String (diff (x, y), 7)); }
    }
    {   // state
        RecallProcessor a; a.applyPreset (15); a.setParam ("clear", 63.0f); juce::MemoryBlock mb; a.getStateInformation (mb);
        RecallProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); bool same = true;
        for (auto* prm : a.getParameters()) { auto* q = b.getParameters()[prm->getParameterIndex()]; if (std::abs (prm->getValue() - q->getValue()) > 1.0e-6f) same = false; }
        check (same && b.presetIndex() == 15, "state: every parameter and the preset name come back");
        a.prepareToPlay (48000, 256); b.prepareToPlay (48000, 256); check (diff (render (a, 48000, 256), render (b, 48000, 256)) < 1.0e-6, "state: the restored plugin sounds the same");
    }
    {   // your own presets and A/B
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("recall-preset-test"); dir.deleteRecursively();
       #if JUCE_WINDOWS
        _putenv_s ("RECALL_PRESET_DIR", dir.getFullPathName().toRawUTF8());
       #else
        setenv ("RECALL_PRESET_DIR", dir.getFullPathName().toRawUTF8(), 1);
       #endif
        RecallProcessor a; a.applyPreset (20); a.setParam ("age", 137.0f); a.setParam ("send", 1.0f); const bool saved = a.saveUserPreset ("my test");
        RecallProcessor b; const bool loaded = b.loadUserPreset ("MY TEST"); bool same = true;
        for (auto* prm : a.getParameters()) { auto* q = b.getParameters()[prm->getParameterIndex()]; const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm)->paramID; if (id != "send" && std::abs (prm->getValue() - q->getValue()) > 1.0e-4f) same = false; }
        check (saved && loaded && same && b.presetName() == "MY TEST" && b.apvts.getRawParameterValue ("send")->load() < 0.5f, "your own preset: saved, found again, loads the same settings and leaves SEND alone");
        RecallProcessor c; c.applyPreset (3); const float t1 = c.apvts.getRawParameterValue ("time")->load(); c.toggleAB(); c.applyPreset (7); const float fb2 = c.apvts.getRawParameterValue ("feedback")->load();
        c.toggleAB(); const bool backA = std::abs (c.apvts.getRawParameterValue ("time")->load() - t1) < 0.01f && c.abSlot() == 0 && c.presetIndex() == 3;
        c.toggleAB(); const bool backB = std::abs (c.apvts.getRawParameterValue ("feedback")->load() - fb2) < 0.01f && c.abSlot() == 1 && c.presetIndex() == 7;
        juce::MemoryBlock mb; c.getStateInformation (mb); RecallProcessor d; d.setStateInformation (mb.getData(), (int) mb.getSize()); d.toggleAB();
        check (backA && backB && std::abs (d.apvts.getRawParameterValue ("time")->load() - t1) < 0.01f, "A/B: both settings come back, also after the project is saved and opened again");
        dir.deleteRecursively();
    }
    {   // the two engines, and the repeats one by one
        auto wetOf = [] (RecallProcessor& a, int total) { a.setParam ("dry", 0.0f); a.setParam ("wet", 100.0f); a.prepareToPlay (48000, 256); juce::AudioBuffer<float> out (2, total); juce::MidiBuffer m;
            for (int o = 0; o < total; o += 256) { juce::AudioBuffer<float> b (2, 256); for (int i = 0; i < 256; ++i) { const float x = o + i < 2400 ? 0.5f * std::sin ((o + i) * 0.06f) * std::sin (3.14159f * (o + i) / 2400.0f) : 0.0f; b.setSample (0, i, x); b.setSample (1, i, x); } a.processBlock (b, m); const int nn = juce::jmin (256, total - o); out.copyFrom (0, o, b, 0, 0, nn); out.copyFrom (1, o, b, 1, 0, nn); } return out; };
        auto lev = [] (const juce::AudioBuffer<float>& b, int ch, int rep) { return juce::Decibels::gainToDecibels (b.getRMSLevel (ch, rep * 14400, 2400), -120.0f); };   // 300 ms a repeat
        RecallProcessor full, eco; for (auto* q : { &full, &eco }) { q->setParam ("sync", 0.0f); q->setParam ("time", 300.0f); q->setParam ("feedback", 60.0f); } eco.setParam ("eco", 1.0f);
        const auto a = wetOf (full, 48000 * 3), b = wetOf (eco, 48000 * 3); double worst = 0; for (int r = 1; r <= 8; ++r) worst = juce::jmax (worst, (double) std::abs (lev (a, 0, r) - lev (b, 0, r)));
        check (worst < 0.05, "CLEAN, repeats 1 to 8: the full engine and ECO give the same levels (largest difference " + juce::String (worst, 3) + " dB)");
        RecallProcessor ed; ed.setParam ("sync", 0.0f); ed.setParam ("time", 300.0f); ed.setParam ("feedback", 60.0f); ed.setParam ("r2gain", -9.0f); ed.setParam ("r3mute", 1.0f); ed.setParam ("r4pan", -100.0f);
        const auto c = wetOf (ed, 48000 * 3);
        const bool ok = std::abs (lev (c, 0, 1) - lev (a, 0, 1)) < 0.05 && std::abs (lev (c, 0, 2) - lev (a, 0, 2) + 9.0) < 0.1 && lev (c, 0, 3) < -90.0 && std::abs (lev (c, 0, 4) - lev (a, 0, 4)) < 0.05 && lev (c, 1, 4) < -90.0 && std::abs (lev (c, 0, 5) - lev (a, 0, 5)) < 0.05;
        check (ok, "repeat 2 at -9 dB, repeat 3 muted, repeat 4 hard left: only those repeats change (2: " + juce::String (lev (c, 0, 2) - lev (a, 0, 2), 1) + " dB, 3: " + juce::String (lev (c, 0, 3), 0) + " dBFS, 4 right: " + juce::String (lev (c, 1, 4), 0) + " dBFS)");
        // INSPECT: capture, then play repeat 3 once
        RecallProcessor in; in.setParam ("sync", 0.0f); in.setParam ("time", 300.0f); in.setParam ("style", 2.0f); in.prepareToPlay (48000, 256); juce::MidiBuffer m;
        auto run = [&] (int blocks, bool sound) { float pk = 0; for (int k = 0; k < blocks; ++k) { juce::AudioBuffer<float> bb (2, 256); for (int i = 0; i < 256; ++i) { const float x = sound ? 0.4f * std::sin ((k * 256 + i) * 0.05f) : 0.0f; bb.setSample (0, i, x); bb.setSample (1, i, x); } in.processBlock (bb, m); pk = juce::jmax (pk, bb.getMagnitude (0, 256)); } return pk; };
        run (100, true); in.inspect.store (true); const float silent = run (20, true); in.engine.audition (3); const float heard = run (40, true); run (160, true); const float after = run (60, true);
        in.inspect.store (false); run (4, false); const float live = run (100, true);
        check (silent < 1.0e-6f && heard > 0.01f && after < 1.0e-4f && live > 0.1f, "INSPECT: silent until a copy is clicked, plays it once and stops, and the delay runs again afterwards");
    }
    {   // processor load: ten seconds of sound through each engine
        for (int style : { 0, 2, 3 }) { double ms[2];
            for (int e = 0; e < 2; ++e) { RecallProcessor a; a.setParam ("style", (float) style); a.setParam ("eco", (float) e); a.prepareToPlay (48000, 512); const auto t0 = juce::Time::getMillisecondCounterHiRes(); render (a, 480000, 512); ms[e] = juce::Time::getMillisecondCounterHiRes() - t0; }
            if (style == 2)
            {   // and when nothing is playing: music, then silence until the echoes are gone, then ten seconds of silence on the clock
                RecallProcessor s; s.setParam ("style", 2.0f); s.prepareToPlay (48000, 512); render (s, 96000, 512); juce::MidiBuffer m; juce::AudioBuffer<float> z (2, 512);
                for (int k = 0; k < 1900; ++k) { z.clear(); s.processBlock (z, m); }
                const auto t0 = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k < 938; ++k) { z.clear(); s.processBlock (z, m); }
                std::printf ("  note  LOOP    ten seconds of silence, once the echoes have gone, take %.0f ms in the full engine\n", juce::Time::getMillisecondCounterHiRes() - t0);
                size_t bytes = 0; for (auto& ch : s.engine.seg) for (auto& g : ch) bytes += g.line.buf.size() * 4; for (auto& ch : s.engine.aud) for (auto& g : ch) bytes += g.line.buf.size() * 4;
                for (int c = 0; c < 2; ++c) bytes += (s.engine.ring[c].size() + s.engine.snip[c].size()) * 4;
                std::printf ("  note  memory for sound at 48 kHz: %.1f MB\n", (double) bytes / 1048576.0);
            }
            std::printf ("  note  %-7s ten seconds of sound take %4.0f ms in the full engine (%.1f %% of one core here), %4.0f ms in ECO (%.1f %%)\n", recall::kStyleNames[style], ms[0], ms[0] / 100.0, ms[1], ms[1] / 100.0); }
    }
    {   // undo: one move at a time
        RecallProcessor a; a.apvts.copyState(); a.undo.clearUndoHistory();         // (copyState does here what the plugin's own timer does in a host: it writes the knobs into the saved state)
        a.undo.beginNewTransaction(); a.setParam ("feedback", 70.0f); a.apvts.copyState(); a.undo.beginNewTransaction(); a.setParam ("wet", 20.0f); a.apvts.copyState();
        const bool can = a.undo.canUndo(); a.undo.undo(); const bool firstBack = std::abs (a.apvts.getRawParameterValue ("wet")->load() - 60.0f) < 0.01f && std::abs (a.apvts.getRawParameterValue ("feedback")->load() - 70.0f) < 0.01f;
        a.undo.undo(); const bool secondBack = std::abs (a.apvts.getRawParameterValue ("feedback")->load() - 40.0f) < 0.01f; a.undo.redo(); const bool again = std::abs (a.apvts.getRawParameterValue ("feedback")->load() - 70.0f) < 0.01f;
        check (can && firstBack && secondBack && again, "undo takes back one move at a time, and redo brings it back");
    }
    {   // bypass: the input, untouched
        RecallProcessor a; a.prepareToPlay (48000, 256); juce::MidiBuffer m; juce::AudioBuffer<float> b (2, 256), ref (2, 256); for (int i = 0; i < 256; ++i) { b.setSample (0, i, sig (i)); b.setSample (1, i, -sig (i)); } ref.makeCopyOf (b);
        a.processBlockBypassed (b, m); check (diff (b, ref) == 0.0, "bypass passes the input through unchanged");
    }
    {   // mono
        RecallProcessor a; juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::mono()); l.outputBuses.add (juce::AudioChannelSet::mono()); l.inputBuses.add (juce::AudioChannelSet::disabled());
        const bool okLayout = a.setBusesLayout (l); a.prepareToPlay (44100, 128); const auto y = render (a, 44100, 128, 1);
        check (okLayout && y.getMagnitude (0, 20000, 20000) > 0.001f, "mono track: accepted, and echoes come out");
    }
    {   // bad input and extremes
        RecallProcessor a; a.setParam ("feedback", 105.0f); a.setParam ("style", 3.0f); a.setParam ("drive", 18.0f); a.setParam ("wet", 100.0f); a.prepareToPlay (48000, 256); juce::MidiBuffer m; float pk = 0; bool finite = true;
        for (int k = 0; k < 800; ++k) { juce::AudioBuffer<float> b (2, 256); for (int i = 0; i < 256; ++i) { float x = sig (k * 256 + i) * 2.0f; if (k == 10 && i == 7) x = std::numeric_limits<float>::quiet_NaN(); if (k == 11 && i == 3) x = std::numeric_limits<float>::infinity(); b.setSample (0, i, x); b.setSample (1, i, x); }
            a.processBlock (b, m); for (int i = 0; i < 256; ++i) { const float v = b.getSample (0, i); if (! std::isfinite (v)) finite = false; pk = juce::jmax (pk, std::abs (v)); } }
        check (finite && pk < 4.0f, "NaN and infinity in, feedback 105 %, drive 18 dB: output stays finite, peak " + juce::String (juce::Decibels::gainToDecibels (pk), 1) + " dBFS");
    }
    {   // every preset at three sample rates, with time and style changing while it plays
        bool ok = true; float worst = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int i = 0; i < recall::kNumPresets; ++i)
        { RecallProcessor a; a.applyPreset (i); a.prepareToPlay (sr, 480); juce::MidiBuffer m;
          for (int k = 0; k < 150; ++k) { juce::AudioBuffer<float> b (2, 480); for (int j = 0; j < 480; ++j) { b.setSample (0, j, sig (k * 480 + j)); b.setSample (1, j, sig (k * 480 + j)); }
              if (k == 60) a.setParam ("division", 5.0f); if (k == 90) a.setParam ("style", (float) ((i + 3) % recall::kStyles)); if (k == 110) a.setParam ("time", 37.0f);
              a.processBlock (b, m); for (int j = 0; j < 480; ++j) { const float v = b.getSample (0, j); if (! std::isfinite (v)) ok = false; worst = juce::jmax (worst, std::abs (v)); } } }
        check (ok && worst < 4.0f, juce::String (recall::kNumPresets) + " presets at 44.1, 48 and 96 kHz with changes while playing: finite, loudest sample " + juce::String (juce::Decibels::gainToDecibels (worst), 1) + " dBFS");
    }
    {   // LEARN: a made-up vocal of three phrases (words with breaths between them, long pauses after), played with the song running
        struct Head : juce::AudioPlayHead { double t = 0; bool on = true;
            juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setTimeInSeconds (t); i.setIsPlaying (on); i.setBpm (120.0); i.setPpqPosition (t * 2.0); return i; } } head;
        const double sr = 48000; const int total = (int) (7.0 * sr);
        const double words[][2] = { { 1.00, 1.25 }, { 1.43, 1.70 }, { 1.85, 2.25 },   { 3.05, 3.30 }, { 3.50, 3.90 },   { 4.90, 5.20 }, { 5.36, 5.70 } };
        std::vector<float> voice ((size_t) total, 0.0f); juce::Random rng (7);
        for (auto& w : words) for (int i = (int) (w[0] * sr); i < (int) (w[1] * sr); ++i)
        { const double e = std::min (1.0, std::min ((i / sr - w[0]) / 0.01, (w[1] - i / sr) / 0.03)); voice[(size_t) i] = (float) (0.3 * e * (rng.nextFloat() * 2.0f - 1.0f)); }
        auto play = [&] (RecallProcessor& p, bool rolling = true)
        {
            juce::AudioBuffer<float> out (2, total); juce::MidiBuffer m; head.on = rolling;
            for (int o = 0; o < total; o += 480) { juce::AudioBuffer<float> b (2, 480); for (int i = 0; i < 480; ++i) { b.setSample (0, i, voice[(size_t) (o + i)]); b.setSample (1, i, voice[(size_t) (o + i)]); }
                head.t = o / sr; p.processBlock (b, m); for (int c = 0; c < 2; ++c) out.copyFrom (c, o, b, c, 0, 480); }
            return out;
        };
        auto db = [&] (const juce::AudioBuffer<float>& b, double from, double to) { return (double) juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (from * sr), (int) ((to - from) * sr)), -120.0f); };
        auto setUp = [&] (RecallProcessor& p) { p.setPlayHead (&head); p.setParam ("sync", 0.0f); p.setParam ("time", 300.0f); p.setParam ("feedback", 60.0f); p.setParam ("send", 1.0f); p.setParam ("throw", 1.0f); p.setParam ("cut", 1.0f); p.prepareToPlay (sr, 480); };

        RecallProcessor a; setUp (a);
        a.startLearn(); play (a);
        { juce::AudioBuffer<float> b (2, 480); b.clear(); juce::MidiBuffer m; head.on = false; a.processBlock (b, m); }       // the song stops: the pass is over
        a.applyLearnResult();
        const float gap = a.apvts.getRawParameterValue ("gap")->load();
        { juce::AudioBuffer<float> b (2, 480); b.clear(); juce::MidiBuffer m; a.processBlock (b, m); }
        check (! a.isLearning() && a.mapThrows() == 3 && gap > 150.0f && gap < 600.0f, "LEARN: one pass finds the 3 phrase ends among 7 words and sets GAP between the breaths and the pauses ("
               + juce::String (a.learnedRuns()) + " stretches of sound, " + juce::String (a.mapThrows()) + " ends, GAP " + juce::String (gap, 0) + " ms)");

        // straight after learning, with no reset, and after the plugin has sat silent with the song stopped
        { juce::MidiBuffer m; head.on = false; for (int k = 0; k < (int) (8.0 * sr / 480); ++k) { juce::AudioBuffer<float> b (2, 480); b.clear(); a.processBlock (b, m); } }
        const auto first = play (a);
        a.prepareToPlay (sr, 480); const auto y = play (a);
        const double early = db (y, 1.32, 2.10), word = db (y, 2.20, 2.50), cut = db (y, 3.08, 3.75), second = db (y, 3.85, 4.15);
        check (a.followingMap() && early < -70.0 && word > -30.0 && second > -30.0, "LEARN: the last word of each phrase comes back one repeat after it, whole, and the words before it are not echoed (before "
               + juce::String (early, 0) + " dB, the word " + juce::String (word, 0) + " dB)");
        {   // that first time through must sound like a clean start. (It used to come out bent: the delay kept the layout of the
            // learning pass while it slept, and slid to the new one under the first throw.)
            float worst = 0; for (int i = (int) (1.7 * sr); i < (int) (2.8 * sr); ++i) worst = juce::jmax (worst, std::abs (first.getSample (0, i) - y.getSample (0, i)));
            check (worst < 1.0e-3f, "LEARN: the first throw of the first time through after learning is the same as from a clean start (largest difference " + juce::String (worst, 5) + ")");
        }
        check (cut < -70.0, "CUT: the echoes of the throw are gone once the next phrase has begun (" + juce::String (cut, 0) + " dB)");
        a.setParam ("cut", 0.0f); a.prepareToPlay (sr, 480); const auto z = play (a);
        check (db (z, 3.08, 3.75) > -45.0, "CUT off: they ring on under the next phrase (" + juce::String (db (z, 3.08, 3.75), 0) + " dB)");

        {   // LEVEL: the thrown ending at half goes in 6 dB quieter; UNDER is left as it is
            a.setParam ("under", 30.0f); a.setParam ("feedback", 0.0f); a.prepareToPlay (sr, 480); const auto full = play (a);
            a.setParam ("level", 50.0f); a.prepareToPlay (sr, 480); const auto half = play (a);
            const double dThrow = db (half, 2.20, 2.50) - db (full, 2.20, 2.50), dUnder = db (half, 1.35, 1.52) - db (full, 1.35, 1.52);
            check (std::abs (dThrow + 6.0) < 0.7 && std::abs (dUnder) < 0.3, "LEVEL at 50 %: the throw is 6 dB quieter, the echoes under the phrase stay (throw " + juce::String (dThrow, 1) + " dB, under " + juce::String (dUnder, 1) + " dB)");
            a.setParam ("under", 0.0f); a.setParam ("level", 100.0f); a.setParam ("feedback", 60.0f);
        }
        juce::MemoryBlock mb; a.getStateInformation (mb); RecallProcessor b2; b2.setPlayHead (&head); b2.setStateInformation (mb.getData(), (int) mb.getSize()); b2.prepareToPlay (sr, 480);
        const auto y2 = play (b2);
        check (b2.mapThrows() == 3 && std::abs (db (y2, 2.20, 2.50) - db (z, 2.20, 2.50)) < 0.5, "LEARN: the map is saved with the project and throws the same words after loading");

        const auto live = play (b2, false);                                     // the song is not running: no map, the live detector
        check (! b2.followingMap() && db (live, 2.2, 3.0) > -60.0, "song stopped: the plugin falls back to listening live");
        b2.forgetLearn(); { juce::AudioBuffer<float> b (2, 480); b.clear(); juce::MidiBuffer m; b2.processBlock (b, m); b2.processBlock (b, m); }
        check (b2.mapThrows() == 0, "forgetting the map: back to live");
    }
    {   // whatever goes in must come to an end: every style, repeats at 86 %, a second of sound thrown in with HOLD, then 40 s of nothing
        juce::String bad; double worst = -200;
        for (int st = 0; st < recall::kStyles; ++st)
        {
            RecallProcessor a; a.setParam ("style", (float) st); a.setParam ("sync", 0.0f); a.setParam ("time", 300.0f); a.setParam ("feedback", 86.0f); a.setParam ("send", 1.0f); a.setParam ("throw", 2.0f); a.setParam ("hold", 1.0f);
            a.prepareToPlay (48000, 480); juce::MidiBuffer m; juce::Random rng (11); double late = 0;
            for (int k = 0; k < 41 * 100; ++k)
            {
                juce::AudioBuffer<float> b (2, 480); b.clear(); if (k < 100) for (int i = 0; i < 480; ++i) { const float v = 0.25f * (rng.nextFloat() * 2.0f - 1.0f); b.setSample (0, i, v); b.setSample (1, i, v); }
                if (k == 100) a.setParam ("hold", 0.0f);
                a.processBlock (b, m); if (k >= 36 * 100) late = juce::jmax (late, (double) b.getMagnitude (0, 480));
            }
            const double db = juce::Decibels::gainToDecibels (late, -200.0); worst = juce::jmax (worst, db); if (db > -70.0) bad << recall::kStyleNames[st] << " " << juce::String (db, 0) << " dB  ";
        }
        check (bad.isEmpty(), "repeats 86 %: in every style the echoes of a held throw have died away 35 s later (loudest " + juce::String (worst, 0) + " dBFS) " + bad);
    }
    {   // DUB: RUNAWAY (repeats 102 %, HOLD): it builds while THROW is held and dies away when it is let go; and a song that stops ends what could never end
        const int idx = [] { for (int i = 0; i < recall::kNumPresets; ++i) if (juce::String (recall::kPresets[i].name) == "DUB: RUNAWAY") return i; return -1; }();
        RecallProcessor a; a.applyPreset (juce::jmax (0, idx)); a.setParam ("send", 1.0f); a.setParam ("hold", 1.0f); a.prepareToPlay (48000, 480); juce::MidiBuffer m; juce::Random rng (5);
        auto run = [&] (RecallProcessor& p, double secs, bool sound) { float pk = 0; for (int k = 0; k < (int) (secs * 100); ++k) { juce::AudioBuffer<float> b (2, 480); b.clear();
            if (sound) for (int i = 0; i < 480; ++i) { const float v = 0.25f * (rng.nextFloat() * 2.0f - 1.0f); b.setSample (0, i, v); b.setSample (1, i, v); }
            p.processBlock (b, m); if (k >= (int) (secs * 100) - 100) pk = juce::jmax (pk, b.getMagnitude (0, 480)); } return (double) juce::Decibels::gainToDecibels (pk, -200.0f); };
        run (a, 1.0, true); const double held = run (a, 20.0, false);            // still held: it must not have died
        a.setParam ("hold", 0.0f); const double let = run (a, 60.0, false);
        check (idx >= 0 && held > -30.0 && let < -60.0, "DUB: RUNAWAY: held for 20 s it is still going (" + juce::String (held, 0) + " dBFS); a minute after letting go it has died away (" + juce::String (let, 0) + " dBFS)");

        struct Head : juce::AudioPlayHead { bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setTimeInSeconds (1.0); i.setIsPlaying (on); i.setBpm (120.0); i.setPpqPosition (2.0); return i; } } head;
        RecallProcessor b; b.setPlayHead (&head); b.setParam ("sync", 0.0f); b.setParam ("time", 300.0f); b.setParam ("feedback", 102.0f); b.setParam ("send", 1.0f); b.prepareToPlay (48000, 480);
        run (b, 1.0, true); const double going = run (b, 5.0, false); head.on = false; const double stopped = run (b, 1.5, false);
        check (going > -30.0 && stopped < -90.0, "repeats 102 %: it goes on while the song plays (" + juce::String (going, 0) + " dBFS) and is emptied when the song stops (" + juce::String (stopped, 0) + " dBFS)");
    }
    {   // KILL: the button and the parameter empty the delay at once; what comes in afterwards is echoed as before; a frozen loop is emptied too
        juce::MidiBuffer m; juce::Random rng (9);
        auto run = [&] (RecallProcessor& p, double secs, bool sound) { float pk = 0; for (int k = 0; k < (int) (secs * 100); ++k) { juce::AudioBuffer<float> b (2, 480); b.clear();
            if (sound) for (int i = 0; i < 480; ++i) { const float v = 0.25f * (rng.nextFloat() * 2.0f - 1.0f); b.setSample (0, i, v); b.setSample (1, i, v); }
            p.processBlock (b, m); if (k >= (int) (secs * 100) - 20) pk = juce::jmax (pk, b.getMagnitude (0, 480)); } return (double) juce::Decibels::gainToDecibels (pk, -200.0f); };
        auto make = [] (RecallProcessor& p) { p.setParam ("sync", 0.0f); p.setParam ("time", 300.0f); p.setParam ("feedback", 95.0f); p.setParam ("send", 1.0f); p.prepareToPlay (48000, 480); };
        RecallProcessor a; make (a); run (a, 1.0, true); const double before = run (a, 2.0, false); a.kill(); const double after = run (a, 0.3, false), later = run (a, 3.0, false);
        run (a, 1.0, true); const double again = run (a, 1.0, false);
        check (before > -30.0 && after < -90.0 && later < -90.0 && again > -30.0, "KILL: echoes at " + juce::String (before, 0) + " dBFS are gone 0.3 s after the click (" + juce::String (after, 0) + " dBFS) and stay gone (" + juce::String (later, 0) + "); new sound is echoed again (" + juce::String (again, 0) + " dBFS)");
        RecallProcessor b; make (b); run (b, 1.0, true); run (b, 1.0, false); b.setParam ("kill", 1.0f); const double pAfter = run (b, 0.3, false); run (b, 1.0, true); const double heldOn = run (b, 1.0, false); b.setParam ("kill", 0.0f);
        RecallProcessor c; make (c); run (c, 1.0, true); c.setParam ("freeze", 1.0f); const double frozen = run (c, 3.0, false); c.kill(); const double fAfter = run (c, 0.5, false);
        check (pAfter < -90.0 && heldOn > -30.0 && frozen > -30.0 && fAfter < -90.0, "KILL as a parameter empties once (" + juce::String (pAfter, 0) + " dBFS) and does not mute while it stays on (" + juce::String (heldOn, 0) + " dBFS); a frozen loop at " + juce::String (frozen, 0) + " dBFS is emptied too (" + juce::String (fAfter, 0) + " dBFS)");
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails;
}
