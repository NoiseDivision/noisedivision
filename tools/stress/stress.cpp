// Stress harness: runs one plugin (createPluginFilter) through the things hosts and users do to it, and prints findings.
// Built with AddressSanitizer, so a buffer overrun stops the run with a report.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <cmath>
#include <thread>
#include <atomic>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct Transport : juce::AudioPlayHead
{
    double bpm = 120, sr = 48000; juce::int64 sample = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing); p.setBpm (bpm); p.setTimeSignature (TimeSignature { 4, 4 });
        p.setTimeInSamples (sample); p.setTimeInSeconds ((double) sample / sr); p.setPpqPosition ((double) sample / sr * bpm / 60.0);
        return p;
    }
};
static Transport tp;
static juce::Random rng (12345);
static int findings = 0;
static void say (const char* tag, const juce::String& s) { std::printf ("%-5s %s\n", tag, s.toRawUTF8()); std::fflush (stdout); if (juce::String (tag) != "ok" && juce::String (tag) != "info") ++findings; }

// music-like test signal: a kick every half second, a bass note, noise hats; stereo, about -12 dBFS peaks
static void fill (juce::AudioBuffer<float>& b, juce::int64 at, double sr, int mainCh)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = (double) (at + i) / sr, k = std::fmod (t, 0.5);
        const double kick = 0.5 * std::exp (-k * 18) * std::sin (2 * 3.14159265 * (50 + 60 * std::exp (-k * 50)) * k);
        const double bass = 0.2 * std::sin (2 * 3.14159265 * 55 * t) + 0.08 * std::sin (2 * 3.14159265 * 440 * t);
        const double hat = (std::fmod (t + 0.25, 0.5) < 0.03 ? 0.15 : 0.02);
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            juce::uint32 h = (juce::uint32) (at + i) * 2654435761u + (juce::uint32) c * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
            const double nz = ((double) (h & 0xffffff) / 8388608.0 - 1.0) * hat;
            b.setSample (c, i, c < mainCh ? (float) (kick + bass + nz) : (float) kick);     // (the other channels: a sidechain, the kick)
        }
    }
}
struct Stat { bool finite = true; float peak = 0; };
static Stat look (const juce::AudioBuffer<float>& b, int ch)
{
    Stat s;
    for (int c = 0; c < juce::jmin (ch, b.getNumChannels()); ++c) for (int i = 0; i < b.getNumSamples(); ++i)
    { const float v = b.getSample (c, i); if (! std::isfinite (v)) s.finite = false; else s.peak = std::max (s.peak, std::abs (v)); }
    return s;
}
struct Rig
{
    std::unique_ptr<juce::AudioProcessor> p; double sr = 48000; int block = 512, chans = 2, outCh = 2; juce::int64 pos = 0;
    void make (double rate, int blk)
    {
        p.reset (createPluginFilter()); sr = rate; block = blk; tp.sr = rate; pos = 0;
        p->setPlayHead (&tp); p->enableAllBuses(); p->setRateAndBufferSizeDetails (rate, blk); p->prepareToPlay (rate, blk);
        chans = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()); outCh = p->getMainBusNumOutputChannels();
    }
    // runs `secs` of the test signal in blocks of `n` (0: the prepared size); returns the last block's stats and the worst
    Stat run (double secs, int n = 0, juce::AudioBuffer<float>* keep = nullptr, bool bypassed = false)
    {
        if (n <= 0) n = block; Stat worst; juce::MidiBuffer midi; const juce::int64 total = (juce::int64) (secs * sr); juce::int64 done = 0;
        if (keep) keep->setSize (outCh, (int) total);
        while (done < total)
        {
            const int len = (int) std::min<juce::int64> (n, total - done);
            juce::AudioBuffer<float> b (chans, len); fill (b, pos, sr, p->getMainBusNumInputChannels());
            tp.sample = pos; midi.clear(); { const juce::int64 q = 24000; const juce::int64 nx = ((pos + q - 1) / q) * q; if (nx < pos + len) midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (int) ((nx / q) % 24), 0.8f), (int) (nx - pos)); }
            if (bypassed) p->processBlockBypassed (b, midi); else p->processBlock (b, midi);
            const auto s = look (b, outCh); worst.finite = worst.finite && s.finite; worst.peak = std::max (worst.peak, s.peak);
            if (keep) for (int c = 0; c < outCh; ++c) keep->copyFrom (c, (int) done, b, c, 0, len);
            pos += len; done += len;
        }
        return worst;
    }
};
static juce::String db (float g) { return juce::String (20 * std::log10 (std::max (g, 1e-9f)), 1) + " dBFS"; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String only = argc > 1 ? argv[1] : "";
    auto want = [&] (const char* t) { return only.isEmpty() || only.contains (t); };
    Rig r; r.make (48000, 512);
    #define params (r.p->getParameters())
    if (only.isEmpty() || only == "default") say ("info", r.p->getName() + ": " + juce::String (params.size()) + " parameters, " + juce::String (r.p->getTotalNumInputChannels()) + " in / " + juce::String (r.p->getTotalNumOutputChannels())
         + " out, latency " + juce::String (r.p->getLatencySamples()) + ", tail " + juce::String (r.p->getTailLengthSeconds(), 2) + " s");

    if (only.startsWith ("dump"))
    {   // dump <file>: the output at the default settings and at 12 random ones, to compare two builds sample for sample
        juce::File f (argc > 2 ? argv[2] : "dump.f32"); f.deleteFile(); juce::FileOutputStream os (f);
        rng.setSeed (4242);
        for (int k = 0; k < 13; ++k)
        {
            r.make (48000, 512);
            if (k > 0) for (auto* prm : params) { float v = rng.nextInt (3) == 0 ? (float) rng.nextInt (2) : rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            juce::AudioBuffer<float> out; r.run (3.0, 512, &out);
            for (int c = 0; c < out.getNumChannels(); ++c) os.write (out.getReadPointer (c), (size_t) out.getNumSamples() * sizeof (float));
        }
        os.flush(); std::printf ("dumped %lld bytes\n", (long long) f.getSize()); return 0;
    }
    if (want ("default"))
    {   // defaults
        const auto s = r.run (6.0);
        say (s.finite && s.peak < 4.0f ? "ok" : "BUG", "defaults, 6 s of music: " + juce::String (s.finite ? "finite" : "NOT FINITE") + ", peak " + db (s.peak));
        // silence: stays silent and finite, and costs no more than music (denormals)
        r.make (48000, 512); r.run (2.0);
        auto timeOf = [&] (bool silent)
        {
            juce::MidiBuffer midi; const auto t0 = juce::Time::getMillisecondCounterHiRes(); float pk = 0; bool fin = true;
            for (int k = 0; k < 400; ++k)
            {
                juce::AudioBuffer<float> b (r.chans, 512); if (silent) b.clear(); else fill (b, r.pos, r.sr, r.p->getMainBusNumInputChannels());
                tp.sample = r.pos; r.p->processBlock (b, midi); r.pos += 512; const auto s2 = look (b, r.outCh); pk = std::max (pk, s2.peak); fin = fin && s2.finite;
                if (silent && k == 399) say (s2.peak < 1e-3f ? "ok" : "note", "silence in: after 4 s the output peak is " + db (s2.peak));
            }
            juce::ignoreUnused (pk, fin); return juce::Time::getMillisecondCounterHiRes() - t0;
        };
        const double tm = timeOf (false), ts = timeOf (true);
        say (ts < tm * 2.5 + 30 ? "ok" : "BUG", "CPU for silence against music: " + juce::String (ts, 0) + " ms / " + juce::String (tm, 0) + " ms (4.3 s each, with the memory checker on)");
    }
    if (want ("nan"))
    {   // one bad sample from a plugin upstream: does the plugin recover?
        for (int kind = 0; kind < 2; ++kind)
        {
            r.make (48000, 512); r.run (1.0);
            juce::AudioBuffer<float> b (r.chans, 512); fill (b, r.pos, r.sr, r.p->getMainBusNumInputChannels());
            b.setSample (0, 100, kind == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity());
            juce::MidiBuffer midi; r.p->processBlock (b, midi); r.pos += 512;
            r.run (3.0); const auto s = r.run (1.0);
            say (s.finite ? "ok" : "BUG", juce::String (kind == 0 ? "one NaN" : "one Inf") + " sample in: 3 s later the output is " + (s.finite ? "finite again, peak " + db (s.peak) : juce::String ("still not finite (stuck until the plugin is reloaded or reset)")));
            if (! s.finite) { r.p->reset(); const auto s2 = r.run (1.0); say ("info", juce::String ("  after the host's reset(): ") + (s2.finite ? "finite" : "still not finite")); }
        }
    }
    if (want ("blocks"))
    {   // block sizes: 1, odd, and larger than promised
        r.make (48000, 512); auto s = r.run (0.05, 1); say (s.finite ? "ok" : "BUG", "blocks of 1 sample: " + juce::String (s.finite ? "finite" : "NOT FINITE"));
        r.make (48000, 512); s = r.run (2.0, 333); say (s.finite ? "ok" : "BUG", "blocks of 333: " + juce::String (s.finite ? "finite" : "NOT FINITE"));
        r.make (48000, 64); r.run (0.5);
        s = r.run (1.0, 4096); say (s.finite ? "ok" : "BUG", "prepared for 64, sent blocks of 4096: no overrun, " + juce::String (s.finite ? "finite" : "NOT FINITE") + ", peak " + db (s.peak));
        s = r.run (1.0, 20000); say (s.finite ? "ok" : "BUG", "prepared for 64, sent blocks of 20000: no overrun, " + juce::String (s.finite ? "finite" : "NOT FINITE"));
        // the same audio in blocks of 512 and of 64: how far apart (time-based effects may differ a little)
        juce::AudioBuffer<float> a, b2; r.make (48000, 512); rng.setSeed (7); r.run (3.0, 512, &a); r.make (48000, 512); rng.setSeed (7); r.run (3.0, 64, &b2);
        float d = 0, pk = 1e-9f; for (int c = 0; c < a.getNumChannels(); ++c) for (int i = 48000; i < a.getNumSamples(); ++i) { d = std::max (d, std::abs (a.getSample (c, i) - b2.getSample (c, i))); pk = std::max (pk, std::abs (a.getSample (c, i))); }
        say (d < 0.02f * pk ? "ok" : "note", "blocks of 512 against 64: largest difference " + db (d) + " (peak " + db (pk) + ")");
    }
    if (want ("bypass"))
    {   // bypassed by the host: the dry sound, delayed by the reported latency?
        r.make (48000, 512); r.run (1.0);
        const int lat = r.p->getLatencySamples();
        juce::MidiBuffer midi; int at = -1; juce::int64 fed = 0;
        for (int k = 0; k < 40 && at < 0; ++k)
        {
            juce::AudioBuffer<float> b (r.chans, 512); b.clear(); if (k == 2) b.setSample (0, 0, 1.0f), b.setSample (juce::jmin (1, r.chans - 1), 0, 1.0f);
            r.p->processBlockBypassed (b, midi);
            for (int i = 0; i < 512; ++i) if (std::abs (b.getSample (0, i)) > 0.5f) { at = (int) (fed + i - 2 * 512); break; }
            fed += 512;
        }
        if (lat == 0) say ("ok", "host bypass: no latency at the default settings, nothing to delay");
        else say (at == lat ? "ok" : "BUG", "host bypass: latency reported " + juce::String (lat) + " samples, the bypassed sound comes out after " + (at < 0 ? juce::String ("(never)") : juce::String (at)) + " samples");
    }
    if (want ("rates"))
    {
        for (double sr : { 22050.0, 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            r.make (sr, 256); const auto s = r.run (1.5);
            say (s.finite && s.peak < 4.0f ? "ok" : "BUG", juce::String (sr, 0) + " Hz: " + (s.finite ? "finite" : "NOT FINITE") + ", peak " + db (s.peak) + ", latency " + juce::String (r.p->getLatencySamples()));
        }
        // prepared again and again, as hosts do
        r.make (48000, 512); for (int k = 0; k < 6; ++k) { r.p->prepareToPlay (k % 2 ? 44100 : 96000, k % 3 ? 128 : 1024); r.block = k % 3 ? 128 : 1024; r.sr = k % 2 ? 44100 : 96000; r.run (0.3); r.p->releaseResources(); }
        r.p->prepareToPlay (48000, 512); r.sr = 48000; r.block = 512; const auto s = r.run (0.5); say (s.finite ? "ok" : "BUG", "prepared and released six times at different rates: " + juce::String (s.finite ? "finite" : "NOT FINITE"));
        r.p->reset(); const auto s2 = r.run (0.5); say (s2.finite ? "ok" : "BUG", "reset() while running: " + juce::String (s2.finite ? "finite" : "NOT FINITE"));
    }
    if (want ("mono"))
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::mono()); l.outputBuses.add (juce::AudioChannelSet::mono());
        for (int i = 1; i < p->getBusCount (true); ++i) l.inputBuses.add (juce::AudioChannelSet::disabled());
        if (p->getBusCount (true) == 0) say ("info", "no input bus (an instrument): mono not tried");
        else if (! p->setBusesLayout (l)) say ("info", "mono in / mono out is not offered");
        else
        {
            p->setPlayHead (&tp); p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512); juce::MidiBuffer midi; bool fin = true; float pk = 0;
            for (int k = 0; k < 200; ++k) { juce::AudioBuffer<float> b (juce::jmax (1, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 512); fill (b, k * 512, 48000, 1); p->processBlock (b, midi); const auto s = look (b, 1); fin = fin && s.finite; pk = std::max (pk, s.peak); }
            say (fin && pk < 4.0f ? "ok" : "BUG", "mono track: " + juce::String (fin ? "finite" : "NOT FINITE") + ", peak " + db (pk));
        }
    }
    if (want ("fuzz"))
    {   // every control at random, at its lowest and at its highest
        r.make (48000, 512); int bad = 0, loud = 0; float worst = 0; juce::String worstAt;
        const int rounds = argc > 2 ? std::atoi (argv[2]) : 60;
        for (int k = 0; k < rounds; ++k)
        {
            juce::String desc;
            for (auto* prm : params)
            {
                const float v = k == 0 ? 0.0f : (k == 1 ? 1.0f : (rng.nextInt (5) == 0 ? (float) rng.nextInt (2) : rng.nextFloat()));
                float sv = v; if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) sv = rp->convertTo0to1 (rp->convertFrom0to1 (v)); if (prm->isBoolean()) sv = v >= 0.5f ? 1.0f : 0.0f;
                prm->setValueNotifyingHost (sv);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            const auto s = r.run (0.6);
            if (! s.finite) { ++bad; if (bad <= 3) { juce::String st; for (auto* prm : params) st << prm->getName (20) << "=" << juce::String (prm->getValue(), 2) << " "; say ("BUG", "random settings (round " + juce::String (k) + "): the output is NOT FINITE. " + st.substring (0, 900)); } r.make (48000, 512); }
            else if (s.peak > worst) { worst = s.peak; worstAt = juce::String (k); }
            if (s.finite && s.peak > 8.0f) ++loud;
        }
        say (bad == 0 ? "ok" : "BUG", juce::String (rounds) + " rounds of random settings (round 0: all lowest, round 1: all highest): " + juce::String (bad) + " not finite; loudest output " + db (worst) + " (round " + worstAt + "); " + juce::String (loud) + " rounds over +18 dBFS");
        // the state: saved, loaded into a new copy, every parameter the same?
        juce::MemoryBlock mb; r.p->getStateInformation (mb);
        std::unique_ptr<juce::AudioProcessor> q (createPluginFilter()); q->setStateInformation (mb.getData(), (int) mb.getSize());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        int differ = 0; juce::String which; auto& qp = q->getParameters();
        for (int i = 0; i < params.size() && i < qp.size(); ++i) if (std::abs (params[i]->getValue() - qp[i]->getValue()) > 2e-3f) { ++differ; if (which.length() < 200) which << params[i]->getName (24) << " (" << juce::String (params[i]->getValue(), 3) << " -> " << juce::String (qp[i]->getValue(), 3) << ") "; }
        say (differ == 0 ? "ok" : "BUG", "state saved and loaded into a new copy: " + juce::String (differ) + " of " + juce::String (params.size()) + " parameters differ " + which);
        // damaged state data
        for (int k = 0; k < 12; ++k)
        {
            juce::MemoryBlock m2 (mb); if (k < 4) m2.setSize (m2.getSize() * (size_t) (k + 1) / 5); else if (k < 8) for (int j = 0; j < 40; ++j) m2[rng.nextInt ((int) m2.getSize())] = (char) rng.nextInt (256); else { m2.setSize ((size_t) (k * 37)); for (size_t j = 0; j < m2.getSize(); ++j) m2[j] = (char) rng.nextInt (256); }
            q->setStateInformation (m2.getData(), (int) m2.getSize());
        }
        q->setStateInformation (nullptr, 0);
        q->setPlayHead (&tp); q->enableAllBuses(); q->setRateAndBufferSizeDetails (48000, 512); q->prepareToPlay (48000, 512);
        { juce::MidiBuffer midi; bool fin = true; for (int k = 0; k < 50; ++k) { juce::AudioBuffer<float> b (juce::jmax (q->getTotalNumInputChannels(), q->getTotalNumOutputChannels()), 512); fill (b, k * 512, 48000, q->getMainBusNumInputChannels()); q->processBlock (b, midi); fin = fin && look (b, q->getMainBusNumOutputChannels()).finite; }
          say (fin ? "ok" : "BUG", "damaged and cut-off state data: no crash, " + juce::String (fin ? "finite afterwards" : "NOT FINITE afterwards")); }
    }
    if (want ("big"))
    {   // random settings, with blocks larger than the host promised (prepared for 128, sent 1024 and 3000)
        r.make (48000, 128); bool fin = true;
        for (int k = 0; k < 24; ++k)
        {
            for (auto* prm : params) { float v = rng.nextInt (4) == 0 ? (float) rng.nextInt (2) : rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
            const auto s = r.run (0.5, k % 2 ? 3000 : 1024); if (! s.finite) { fin = false; r.make (48000, 128); }
        }
        say (fin ? "ok" : "BUG", "24 rounds of random settings with blocks larger than promised: " + juce::String (fin ? "finite" : "NOT FINITE"));
    }
    if (want ("latency"))
    {   // is the sound really as late as the plugin tells the host? (the input against the output, around the reported latency and around zero)
        r.make (48000, 512); int wrong = 0, judged = 0; juce::String ex;
        for (int k = 0; k < 40; ++k)
        {
            if (k > 0) for (auto* prm : params) { float v = rng.nextInt (3) == 0 ? (float) rng.nextInt (2) : rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60); r.run (0.5); juce::MessageManager::getInstance()->runDispatchLoopUntil (60); r.run (0.3);
            const int lat = r.p->getLatencySamples(); const int N = 48000; std::vector<float> in ((size_t) N), out ((size_t) N); juce::MidiBuffer midi; int done = 0;
            while (done < N)
            {
                juce::AudioBuffer<float> b (r.chans, 512); fill (b, r.pos, r.sr, r.p->getMainBusNumInputChannels()); const int len = std::min (512, N - done);
                // (for this test the track itself is plain noise, the same on both sides: nothing periodic, so the delay shows as one sharp peak)
                for (int i = 0; i < 512; ++i) { juce::uint32 h = (juce::uint32) (r.pos + i) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; const float nz = (float) (((double) (h & 0xffffff) / 8388608.0 - 1.0) * 0.12);
                                                for (int c = 0; c < r.p->getMainBusNumInputChannels(); ++c) b.setSample (c, i, nz); }
                for (int i = 0; i < len; ++i) in[(size_t) (done + i)] = b.getSample (0, i);
                tp.sample = r.pos; r.p->processBlock (b, midi); r.pos += 512;
                for (int i = 0; i < len; ++i) out[(size_t) (done + i)] = b.getSample (0, i);
                done += len;
            }
            auto corr = [&] (int lag) { double a = 0, ee = 0, oo = 0; for (int i = 20000; i < N - 1; ++i) { if (i - lag < 0) continue; const double x = in[(size_t) (i - lag)], y = out[(size_t) i]; a += x * y; ee += x * x; oo += y * y; } return std::abs (a) / std::sqrt (ee * oo + 1e-30); };
            double best = 0; int bestLag = -1;
            for (int lag = 0; lag <= 160; ++lag) { const double c = corr (lag); if (c > best) { best = c; bestLag = lag; } }
            for (int lag = std::max (161, lat - 160); lag <= lat + 160; ++lag) { const double c = corr (lag); if (c > best) { best = c; bestLag = lag; } }
            if (best < 0.5 || ! std::isfinite (best)) continue;       // (the settings changed the sound too much to judge)
            ++judged;
            if (std::abs (bestLag - lat) > 3) { ++wrong; if (ex.length() < 300) ex << "[round " << k << ": reported " << lat << ", measured " << bestLag << ", match " << juce::String (best, 2) << "] "; }
        }
        say (wrong == 0 ? "ok" : "BUG", "reported latency against the measured delay: " + juce::String (wrong) + " of " + juce::String (judged) + " settings that could be judged are off " + ex);
    }
    if (want ("threads"))
    {   // as in a host: audio on its own thread while the window is open, knobs move, and the project is saved and presets (states) are loaded
        r.make (48000, 256); std::atomic<bool> stop { false }, fin { true };
        juce::MemoryBlock base; r.p->getStateInformation (base);
        std::vector<juce::MemoryBlock> states;
        for (int k = 0; k < 6; ++k) { for (auto* prm : params) { float v = rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); } juce::MessageManager::getInstance()->runDispatchLoopUntil (30); juce::MemoryBlock m; r.p->getStateInformation (m); states.push_back (m); }
        std::thread audio ([&]
        {
            juce::MidiBuffer midi; juce::int64 pos = 0;
            while (! stop.load())
            {
                juce::AudioBuffer<float> b (r.chans, 256); fill (b, pos, 48000, r.p->getMainBusNumInputChannels()); tp.sample = pos;
                r.p->processBlock (b, midi); pos += 256; if (! look (b, r.outCh).finite) fin = false;
            }
        });
        const auto t0 = juce::Time::getMillisecondCounter(); int k = 0; std::unique_ptr<juce::AudioProcessorEditor> ed;
        while (juce::Time::getMillisecondCounter() - t0 < 12000)
        {
            ++k;
            if (k % 40 == 1) { ed.reset(); if (k % 80 == 1) ed.reset (r.p->createEditor()); }
            if (k % 3 == 0) for (int j = 0; j < 4 && params.size() > 0; ++j) { auto* prm = params[rng.nextInt (params.size())]; float v = rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); }
            if (k % 7 == 0) { juce::MemoryBlock m; r.p->getStateInformation (m); }
            if (k % 25 == 0) { const auto& m = states[(size_t) rng.nextInt ((int) states.size())]; r.p->setStateInformation (m.getData(), (int) m.getSize()); }
            if (ed != nullptr && k % 10 == 0) { juce::Image img (juce::Image::ARGB, juce::jmax (1, ed->getWidth()), juce::jmax (1, ed->getHeight()), true); juce::Graphics g (img); ed->paintEntireComponent (g, true); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (12);
        }
        ed.reset(); stop = true; audio.join();
        say (fin.load() ? "ok" : "note", "12 s with audio on its own thread, the window opening and closing, knobs moving, the state saved and six different states loaded: no crash, " + juce::String (fin.load() ? "finite throughout" : "some blocks not finite"));
    }
    if (want ("bypass2"))
    {   // host bypass at random settings: always the dry sound, as late as the latency reported at that moment
        r.make (48000, 512); int wrong = 0, withLat = 0; juce::String ex;
        for (int k = 0; k < 40; ++k)
        {
            for (auto* prm : params) { float v = rng.nextInt (3) == 0 ? (float) rng.nextInt (2) : rng.nextFloat(); if (prm->isBoolean()) v = v >= 0.5f ? 1.0f : 0.0f; prm->setValueNotifyingHost (v); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (80); r.run (0.4); juce::MessageManager::getInstance()->runDispatchLoopUntil (80); r.run (0.2);
            const int lat = r.p->getLatencySamples(); if (lat > 0) ++withLat;
            juce::MidiBuffer midi; int at = -1; juce::int64 fed = 0; const int blocks = lat / 512 + 6;
            for (int j = 0; j < lat / 512 + 2; ++j) { juce::AudioBuffer<float> b (r.chans, 512); b.clear(); r.p->processBlockBypassed (b, midi); }      // (the music still on its way out goes first)
            for (int j = 0; j < blocks; ++j)
            {
                juce::AudioBuffer<float> b (r.chans, 512); b.clear(); if (j == 2) b.setSample (0, 7, 1.0f);
                r.p->processBlockBypassed (b, midi);
                for (int i = 0; i < 512 && at < 0; ++i) if (std::abs (b.getSample (0, i)) > 0.5f) at = (int) (fed + i - 2 * 512 - 7);
                fed += 512;
            }
            if (at != lat) { ++wrong; if (ex.length() < 200) ex << "[reported " << lat << ", came out after " << at << "] "; }
        }
        say (wrong == 0 ? "ok" : "BUG", "host bypass at 40 random settings (" + juce::String (withLat) + " of them with latency): " + juce::String (wrong) + " wrong " + ex);
    }
    if (want ("transport"))
    {   // the song position doing odd things
        r.make (48000, 512); bool fin = true; juce::MidiBuffer midi;
        const double bpms[] = { 120, 0, 999, 20, 300, 1e-3 };
        for (int k = 0; k < 600; ++k)
        {
            juce::AudioBuffer<float> b (r.chans, 512); fill (b, r.pos, r.sr, r.p->getMainBusNumInputChannels());
            tp.bpm = bpms[(k / 100) % 6]; tp.playing = (k / 37) % 3 != 0;
            tp.sample = k % 50 == 0 ? (juce::int64) (rng.nextInt (20000000) - 2000000) : tp.sample + 512;        // jumps, also to before zero
            r.p->processBlock (b, midi); r.pos += 512; fin = fin && look (b, r.outCh).finite;
        }
        tp.bpm = 120; tp.playing = true;
        say (fin ? "ok" : "BUG", "tempo 0 to 999, jumps, a position before zero, stop and start: " + juce::String (fin ? "finite" : "NOT FINITE"));
    }
    if (want ("editor"))
    {   // the window: opened, run, closed, three times, while audio runs
        r.make (48000, 512);
        for (int k = 0; k < 3; ++k)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (r.p->createEditor());
            if (ed == nullptr) { say ("info", "no window"); break; }
            for (int j = 0; j < 6; ++j) { r.run (0.1); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
            if (k == 1) for (auto* prm : params) prm->setValueNotifyingHost (rng.nextFloat());
            juce::Image img (juce::Image::ARGB, juce::jmax (1, ed->getWidth()), juce::jmax (1, ed->getHeight()), true); { juce::Graphics g (img); ed->paintEntireComponent (g, true); }
            ed.reset(); juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        }
        say ("ok", "window opened, painted and closed three times while audio ran");
    }
    r.p.reset(); juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    std::printf ("done: %d finding(s)\n", findings);
    return 0;
}
