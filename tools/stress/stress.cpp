// Stress harness: runs one plugin (createPluginFilter) through the things hosts and users do to it, and prints findings.
// Built with AddressSanitizer, so a buffer overrun stops the run with a report.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <cmath>
#include <thread>
#include <atomic>
#include <complex>
#include <cstdlib>
#include <cstring>
#include <algorithm>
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
            if (std::abs (bestLag - lat) > 3 && std::getenv ("ND_PHASE_DETAIL") != nullptr)
            {   // the settings of a round that is off, to reproduce it (ND_PHASE_SET takes them back)
                juce::String s; for (auto* prm : params) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm)) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) s << w->getParameterID() << "=" << rp->convertFrom0to1 (rp->getValue()) << ",";
                std::printf ("   round %d settings: %s\n", k, s.toRawUTF8());
            }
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
            if (k == 0) if (const char* snap = std::getenv ("ND_SNAP")) { juce::File f (snap); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat png; png.writeImageToStream (img, o); }   // (a picture of the window)
            ed.reset(); juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        }
        say ("ok", "window opened, painted and closed three times while audio ran");
    }
    if (only == "principles")
    {   // THE MASTERING PRINCIPLES (not in the default run), at the default settings (ND_PHASE_SET applies here too):
        // level change, true peak out, side in the lows (from mono lows in), mono fold-down loss, width at the top,
        // how square a 50 Hz sine comes out (THD), DC. Findings (PRINCIPLE): DC, side made in the lows, mono loss made,
        // true-peak overs above 0 dBTP. The rest is colour by design: printed for judging.
        const double sr = 48000; r.make (sr, 512);
        if (const char* set = std::getenv ("ND_PHASE_SET"))
            for (auto& kv : juce::StringArray::fromTokens (set, ",", ""))
                for (auto* prm : params)
                    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); w != nullptr && w->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const int inCh = r.p->getMainBusNumInputChannels(), total = (int) (sr * 8), lead = (int) (sr * 3);
        const double pi = juce::MathConstants<double>::pi;
        auto runSig = [&] (const std::vector<float>& L, const std::vector<float>& R, std::vector<float>& oL, std::vector<float>& oR)
        {
            oL.assign (L.size(), 0.0f); oR.assign (L.size(), 0.0f); juce::MidiBuffer midi;
            for (int at = 0; at < (int) L.size(); at += 512)
            {
                const int len = std::min (512, (int) L.size() - at); juce::AudioBuffer<float> b (r.chans, len); b.clear();
                b.copyFrom (0, 0, L.data() + at, len); if (inCh > 1) b.copyFrom (1, 0, R.data() + at, len);
                tp.sample = at; midi.clear(); r.p->processBlock (b, midi);
                std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, oL.data() + at);
                std::copy (b.getReadPointer (r.outCh > 1 ? 1 : 0), b.getReadPointer (r.outCh > 1 ? 1 : 0) + len, oR.data() + at);
            }
        };
        // music: kick, a 55 Hz bass and its octaves (all mono), hats and a wide pad on top (stereo)
        std::vector<float> L ((size_t) total), R ((size_t) total);
        for (int i = 0; i < total; ++i)
        {
            const double t = i / sr, k = std::fmod (t, 0.5);
            const double kick = 0.45 * std::exp (-k * 18) * std::sin (2 * pi * (50 + 60 * std::exp (-k * 50)) * k);
            const double bass = 0.18 * std::sin (2 * pi * 55 * t) + 0.06 * std::sin (2 * pi * 110 * t);
            juce::uint32 h1 = (juce::uint32) i * 2654435761u; h1 ^= h1 >> 15; h1 *= 2246822519u; h1 ^= h1 >> 13;
            juce::uint32 h2 = (juce::uint32) i * 40503u + 977u; h2 ^= h2 >> 15; h2 *= 2654435761u; h2 ^= h2 >> 13;
            const double hat = std::fmod (t + 0.25, 0.5) < 0.03 ? 0.12 : 0.015;
            const double n1 = ((double) (h1 & 0xffffff) / 8388608.0 - 1.0) * hat, n2 = ((double) (h2 & 0xffffff) / 8388608.0 - 1.0) * hat;
            const double padL = 0.05 * std::sin (2 * pi * 440 * t) + 0.03 * std::sin (2 * pi * 660.5 * t), padR = 0.05 * std::sin (2 * pi * 441.5 * t) + 0.03 * std::sin (2 * pi * 659 * t);
            L[(size_t) i] = (float) (kick + bass + n1 + padL); R[(size_t) i] = (float) (kick + bass + n2 + padR);
        }
        std::vector<float> oL, oR; runSig (L, R, oL, oR);
        const int lat = juce::jlimit (0, total / 4, r.p->getLatencySamples());
        // simple one-pole-free band measures: a 4th-order Butterworth low (120 Hz) and high (8 kHz) on mid and side
        auto band = [&] (const std::vector<float>& x, bool low, double fc, int from, int to)
        {
            juce::dsp::IIR::Filter<double> f1, f2;
            auto c = low ? juce::dsp::IIR::Coefficients<double>::makeLowPass (sr, fc, 0.5412) : juce::dsp::IIR::Coefficients<double>::makeHighPass (sr, fc, 0.5412);
            auto c2 = low ? juce::dsp::IIR::Coefficients<double>::makeLowPass (sr, fc, 1.3066) : juce::dsp::IIR::Coefficients<double>::makeHighPass (sr, fc, 1.3066);
            f1.coefficients = c; f2.coefficients = c2; double e = 0;
            for (int i = 0; i < to; ++i) { const double y = f2.processSample (f1.processSample (x[(size_t) i])); if (i >= from) e += y * y; }
            return e / std::max (1, to - from);
        };
        auto ms = [&] (const std::vector<float>& a, const std::vector<float>& b, std::vector<float>& m, std::vector<float>& s)
        { m.resize (a.size()); s.resize (a.size()); for (size_t i = 0; i < a.size(); ++i) { m[i] = 0.5f * (a[i] + b[i]); s[i] = 0.5f * (a[i] - b[i]); } };
        std::vector<float> iM, iS, oM, oS; ms (L, R, iM, iS); ms (oL, oR, oM, oS);
        auto db10 = [] (double e) { return 10 * std::log10 (std::max (e, 1e-20)); };
        auto rmsE = [&] (const std::vector<float>& x, int from, int to) { double e = 0; for (int i = from; i < to; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return e / std::max (1, to - from); };
        const int a0 = lead, a1 = total - 1, b0 = lead + lat, b1 = total - 1;
        const double inE = 0.5 * (rmsE (L, a0, a1) + rmsE (R, a0, a1)), outE = 0.5 * (rmsE (oL, b0, b1) + rmsE (oR, b0, b1));
        const double gainDb = db10 (outE) - db10 (inE);
        const double sideLowOut = db10 (band (oS, true, 120, b0, b1)) - db10 (band (oM, true, 120, b0, b1)), sideLowIn = db10 (band (iS, true, 120, a0, a1)) - db10 (band (iM, true, 120, a0, a1));
        const double monoIn = db10 (rmsE (iM, a0, a1)) - db10 (inE), monoOut = db10 (rmsE (oM, b0, b1)) - db10 (outE);
        const double topIn = db10 (band (iS, false, 8000, a0, a1)) - db10 (band (iM, false, 8000, a0, a1)), topOut = db10 (band (oS, false, 8000, b0, b1)) - db10 (band (oM, false, 8000, b0, b1));
        double dc = 0, dcIn = 0; for (int i = b0; i < b1; ++i) dc += 0.5 * (oL[(size_t) i] + oR[(size_t) i]); dc /= std::max (1, b1 - b0);
        for (int i = a0; i < a1; ++i) dcIn += 0.5 * (L[(size_t) i] + R[(size_t) i]); dcIn /= std::max (1, a1 - a0);
        // the true peak: 4x by windowed sinc between the samples
        auto truePeak = [&] (const std::vector<float>& x, int from, int to)
        {
            double tpk = 0, spk = 0;
            for (int i = from + 16; i < to - 16; ++i)
            {
                spk = std::max (spk, (double) std::abs (x[(size_t) i]));
                for (int ph = 1; ph < 4; ++ph)
                {
                    const double fr = ph / 4.0; double v = 0;
                    for (int k = -15; k <= 16; ++k) { const double tt = k - fr, w = 0.5 + 0.5 * std::cos (pi * tt / 17.0); v += x[(size_t) (i + k)] * (std::abs (tt) < 1e-9 ? 1.0 : std::sin (pi * tt) / (pi * tt)) * w; }
                    tpk = std::max (tpk, std::abs (v));
                }
            }
            return std::make_pair (std::max (tpk, spk), spk);
        };
        const auto tL = truePeak (oL, b0, b1), tR = truePeak (oR, b0, b1);
        const double tpDb = 20 * std::log10 (std::max (1e-9, std::max (tL.first, tR.first))), spDb = 20 * std::log10 (std::max (1e-9, std::max (tL.second, tR.second)));
        // a 50 Hz sine at -6 dBFS, mono: harmonics out (how square the lows come out)
        std::vector<float> sL ((size_t) total), sR; for (int i = 0; i < total; ++i) sL[(size_t) i] = (float) (0.5 * std::sin (2 * pi * 50 * i / sr)); sR = sL;
        std::vector<float> qL, qR; runSig (sL, sR, qL, qR);
        auto goertzel = [&] (const std::vector<float>& x, double f, int from, int to) { double re = 0, im = 0; for (int i = from; i < to; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * pi * (i - from) / (to - from)); re += x[(size_t) i] * w * std::cos (2 * pi * f * i / sr); im += x[(size_t) i] * w * std::sin (2 * pi * f * i / sr); } return std::hypot (re, im); };
        const int c0 = lead + lat, c1 = lead + lat + (int) sr;
        const double fund = goertzel (qL, 50, c0, c1); double harm = 0; for (int h = 2; h <= 9; ++h) harm += std::pow (goertzel (qL, 50.0 * h, c0, c1), 2);
        const double thd = fund > 1e-9 ? 100 * std::sqrt (harm) / fund : 0;
        juce::String line;
        line << "level " << (gainDb >= 0 ? "+" : "") << juce::String (gainDb, 1) << " dB | true peak " << juce::String (tpDb, 2) << " dBTP (sample " << juce::String (spDb, 2) << ")"
             << " | side under 120 Hz " << juce::String (sideLowOut, 1) << " dB (in " << juce::String (sideLowIn, 1) << ")"
             << " | mono " << juce::String (monoOut, 1) << " dB (in " << juce::String (monoIn, 1) << ")"
             << " | width over 8 kHz " << juce::String (topOut, 1) << " dB (in " << juce::String (topIn, 1) << ")"
             << " | 50 Hz THD " << juce::String (thd, 2) << " % | DC " << juce::String (20 * std::log10 (std::max (1e-9, std::abs (dc))), 1) << " dBFS (in " << juce::String (20 * std::log10 (std::max (1e-9, std::abs (dcIn))), 1) << ")";
        say ("info", "principles at the defaults: " + line);
        if (std::abs (dc) > std::abs (dcIn) + 0.003) say ("PRINCIPLE", "DC offset out: " + juce::String (20 * std::log10 (std::abs (dc)), 1) + " dBFS (lost headroom)");
        if (sideLowOut > -24 && sideLowOut > sideLowIn + 6) say ("PRINCIPLE", "side made under 120 Hz from mono lows: " + juce::String (sideLowOut, 1) + " dB against the middle (the lows should stay mono)");
        if (monoOut < monoIn - 1.0) say ("PRINCIPLE", "mono fold-down loses " + juce::String (monoIn - monoOut, 1) + " dB more than the input did (it falls apart on a mono PA)");
        if (tpDb > 0.05) say ("PRINCIPLE", "true peak over 0 dBTP: " + juce::String (tpDb, 2) + " dBTP (sample peak " + juce::String (spDb, 2) + " dBFS)");
    }
    if (only == "phase")
    {   // PHASE COST (not in the default run): how much higher the peaks get through the plugin's phase alone, at its default settings.
        // Its linear response H (frequency and phase) is measured with quiet noise (the same on both sides, nothing on a sidechain);
        // test signals are then put through H and through a linear-phase filter with the same |H|. Same frequency curve, same
        // energy: the difference in peak level is the headroom the phase costs (a minimum-phase low cut rotates the phase of a kick
        // and raises its peak, so a limiter after it works harder for nothing).
        const int N = 32768, half = N / 2; const double sr = 48000;
        r.make (sr, 512);
        if (const char* set = std::getenv ("ND_PHASE_SET"))          // id=value (the real value), comma separated: measure at those settings
            for (auto& kv : juce::StringArray::fromTokens (set, ",", ""))
                for (auto* prm : params)
                    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); w != nullptr && w->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) { rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue())); std::printf ("   (set %s = %s)\n", kv.toRawUTF8(), rp->getCurrentValueAsText().toRawUTF8()); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const int inCh = r.p->getMainBusNumInputChannels();
        juce::dsp::FFT fft (15);
        std::vector<std::complex<double>> sxy ((size_t) half + 1), sxx ((size_t) half + 1); std::vector<double> syy ((size_t) half + 1, 0.0);
        const int total = (int) (sr * 24), lead = (int) (sr * 2);
        std::vector<float> xin ((size_t) total), yout ((size_t) total);
        juce::Random nr (77); for (auto& v : xin) v = (nr.nextFloat() * 2 - 1) * 0.087f;       // about -24 dBFS RMS
        juce::MidiBuffer midi;
        for (int at = 0; at < total; at += 512)
        {
            const int len = std::min (512, total - at); juce::AudioBuffer<float> b (r.chans, len); b.clear();
            for (int c = 0; c < inCh; ++c) b.copyFrom (c, 0, xin.data() + at, len);
            tp.sample = at; midi.clear(); r.p->processBlock (b, midi);
            std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, yout.data() + at);
        }
        std::vector<float> win ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N));
        std::vector<float> fx ((size_t) N * 2), fy ((size_t) N * 2); int segs = 0;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);       // (a latency told from a timer is in by now)
        const int measLat = juce::jlimit (0, 48000, r.p->getLatencySamples());
        for (int s0 = lead; s0 + N + measLat <= total; s0 += N / 2, ++segs)
        {
            std::fill (fx.begin(), fx.end(), 0.0f); std::fill (fy.begin(), fy.end(), 0.0f);
            for (int i = 0; i < N; ++i) { fx[(size_t) i] = xin[(size_t) (s0 + i)] * win[(size_t) i]; fy[(size_t) i] = yout[(size_t) (s0 + i + measLat)] * win[(size_t) i]; }   // (lined up by the reported latency)
            fft.performRealOnlyForwardTransform (fx.data()); fft.performRealOnlyForwardTransform (fy.data());
            for (int k = 0; k <= half; ++k)
            {
                const std::complex<double> X (fx[(size_t) (2 * k)], fx[(size_t) (2 * k + 1)]), Y (fy[(size_t) (2 * k)], fy[(size_t) (2 * k + 1)]);
                sxy[(size_t) k] += Y * std::conj (X); sxx[(size_t) k] += X * std::conj (X); syy[(size_t) k] += std::norm (Y);
            }
        }
        // H and how much of the output it explains (coherence) between 30 Hz and 12 kHz
        std::vector<std::complex<double>> H ((size_t) half + 1); double coh = 0; int nc = 0; double gainSum = 0;
        for (int k = 0; k <= half; ++k)
        {
            H[(size_t) k] = sxx[(size_t) k].real() > 1e-30 ? sxy[(size_t) k] / sxx[(size_t) k].real() : 0.0;
            const double f = k * sr / N;
            if (f >= 30 && f <= 12000 && syy[(size_t) k] > 1e-30) { coh += std::norm (sxy[(size_t) k]) / (sxx[(size_t) k].real() * syy[(size_t) k]); ++nc; gainSum += std::abs (H[(size_t) k]); }
        }
        coh /= std::max (1, nc);
        if (coh < 0.9 || gainSum < 1e-6)
            say ("info", "phase cost: not judged (the plugin is not a steady filter at its default settings: coherence " + juce::String (coh, 2) + ")");
        else
        {
            // the test signals, N samples, circular
            const double pi = juce::MathConstants<double>::pi;
            std::vector<std::vector<double>> sig (5, std::vector<double> ((size_t) N, 0.0)); const char* names[] = { "kick", "kick + bass", "saw bass 56 Hz", "music", "voice 147 Hz" };
            for (int i = 0; i < N / 2; ++i) { const double t = i / sr; sig[0][(size_t) (i + N / 4)] = 0.8 * std::exp (-t * 14) * std::sin (2 * pi * (48 * t + 70.0 / 40 * (1 - std::exp (-40 * t)))); }
            for (int i = 0; i < N; ++i) { const double f0 = 38 * sr / N; double saw = 0; for (int h = 1; f0 * h < 12000; ++h) saw += std::sin (2 * pi * f0 * h * i / sr) / h; sig[2][(size_t) i] = 0.3 * saw; sig[1][(size_t) i] = sig[0][(size_t) i] + 0.25 * std::sin (2 * pi * f0 * i / sr); }
            { juce::AudioBuffer<float> b (1, N); fill (b, 12345, sr, 1); for (int i = 0; i < N; ++i) sig[3][(size_t) i] = b.getSample (0, i) * 0.5 * (1 - std::cos (2 * pi * i / N)); }
            { const double f0 = 100 * sr / N; for (int i = 0; i < N; ++i) { double v = 0; for (int h = 1; f0 * h < 10000; ++h) v += std::sin (2 * pi * f0 * h * i / sr) / std::pow (h, 1.2); sig[4][(size_t) i] = 0.25 * v; } }   // (a buzz like a sung vowel)
            std::vector<double> costs;
            juce::String line;
            for (int s = 0; s < 5; ++s)
            {
                std::vector<float> a ((size_t) N * 2, 0.0f); for (int i = 0; i < N; ++i) a[(size_t) i] = (float) sig[(size_t) s][(size_t) i];
                fft.performRealOnlyForwardTransform (a.data());
                std::vector<float> y1 ((size_t) N * 2, 0.0f), y2 ((size_t) N * 2, 0.0f);
                for (int k = 0; k <= half; ++k)
                {
                    const std::complex<double> A (a[(size_t) (2 * k)], a[(size_t) (2 * k + 1)]), P = A * H[(size_t) k], Z = A * std::abs (H[(size_t) k]);
                    y1[(size_t) (2 * k)] = (float) P.real(); y1[(size_t) (2 * k + 1)] = (float) P.imag(); y2[(size_t) (2 * k)] = (float) Z.real(); y2[(size_t) (2 * k + 1)] = (float) Z.imag();
                }
                fft.performRealOnlyInverseTransform (y1.data()); fft.performRealOnlyInverseTransform (y2.data());
                float p1 = 0, p2 = 0; for (int i = 0; i < N; ++i) { p1 = std::max (p1, std::abs (y1[(size_t) i])); p2 = std::max (p2, std::abs (y2[(size_t) i])); }
                const double c = 20 * std::log10 (std::max (1e-12f, p1) / std::max (1e-12f, p2)); costs.push_back (c);
                line << names[s] << " " << (c >= 0 ? "+" : "") << juce::String (c, 2) << " dB" << (s < 4 ? ", " : "");
            }
            const double worst = *std::max_element (costs.begin(), costs.end());
            if (std::getenv ("ND_PHASE_DETAIL") != nullptr)
            {   // where: the level and the phase turn (beyond the plugin's own delay) at some frequencies
                const double lat = 0; juce::String det ("   ");      // (the output was lined up by the latency already)
                for (double f : { 5.0, 10.0, 20.0, 30.0, 50.0, 80.0, 120.0, 200.0, 400.0, 1000.0, 2500.0, 6000.0, 12000.0 })
                {
                    const int k = (int) std::lround (f * N / sr); const auto h = H[(size_t) k];
                    double ph = std::arg (h) + 2 * juce::MathConstants<double>::pi * f * lat / sr; ph = std::remainder (ph, 2 * juce::MathConstants<double>::pi);
                    det << juce::String (f, 0) << " Hz " << juce::String (20 * std::log10 (std::max (1e-9, std::abs (h))), 1) << " dB " << juce::String (ph * 180 / juce::MathConstants<double>::pi, 0) << "deg | ";
                }
                std::printf ("%s\n", det.toRawUTF8());
            }
            say (worst > 0.5 ? "PHASE" : "ok", "phase cost at the defaults: " + line + " (peak against the same curve in linear phase; coherence " + juce::String (coh, 3) + ")");
        }
    }
    if (only == "prering_sc")
    {   // PRE-RINGING UNDER DUCKING (only when asked): isolated sharp sounds on the main input (click, pluck, hat) while a hero
        // plays, through the sidechain (ND_SC_HERO=1) or through a second instance of the plugin with ND_HERO_SET's settings
        // (instances that hear each other, like SAUCE's roles). Anything out of the main path before a sound is smeared ahead of it.
        // The output is lined up by the reported latency; ND_PHASE_SET sets this instance.
        const double sr = 48000; r.make (sr, 512);
        auto setAll = [&] (juce::AudioProcessor& proc, const char* set)
        {
            if (set == nullptr) return;
            for (auto& kv : juce::StringArray::fromTokens (set, ",", ""))
                for (auto* prm : proc.getParameters())
                    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); w != nullptr && w->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        };
        setAll (*r.p, std::getenv ("ND_PHASE_SET"));
        std::unique_ptr<juce::AudioProcessor> hero;
        if (const char* hs = std::getenv ("ND_HERO_SET"))
        {
            hero.reset (createPluginFilter()); hero->setPlayHead (&tp); hero->enableAllBuses(); hero->setRateAndBufferSizeDetails (sr, 512); hero->prepareToPlay (sr, 512);
            setAll (*hero, hs);
        }
        const bool viaSc = std::getenv ("ND_SC_HERO") != nullptr;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        const int inCh = r.p->getMainBusNumInputChannels(), hch = hero ? hero->getTotalNumInputChannels() : 0;
        const double pi = juce::MathConstants<double>::pi;
        const char* names[] = { "click", "pluck", "hat" };
        const int hits = 4, gap = (int) sr;
        for (int s = 0; s < 3; ++s)
        {
            const int total = gap * (hits + 1); std::vector<float> xin ((size_t) total, 0.0f), hv ((size_t) total, 0.0f), yout ((size_t) total, 0.0f);
            juce::Random nr (7); double prev = 0;
            for (int i = 0; i < total; ++i)
            {   // the hero: a voice-like buzz at 147 Hz with harmonics, all the time (so the cut is on when the sounds come)
                const double t = i / sr; double v = 0; for (int h = 1; h < 40; ++h) v += std::sin (2 * pi * 147 * h * t) / std::pow (h, 1.1); hv[(size_t) i] = (float) (0.25 * v);
            }
            for (int h = 0; h < hits; ++h)
            {
                const int at = gap * (h + 1) - gap / 2;
                for (int i = 0; i < (int) (sr * 0.4); ++i)
                {
                    const double t = i / sr; double v = 0;
                    if (s == 0) v = i == 0 ? 0.7 : 0.0;
                    else if (s == 1) { double q = 0; for (int k = 1; k < 25; ++k) q += std::sin (2 * pi * 440 * k * t) / k; v = 0.4 * std::exp (-t * 12) * q; }   // a pluck: a saw note, struck
                    else { const double n = nr.nextFloat() * 2 - 1; v = 0.5 * std::exp (-t * 90) * (n - prev); prev = n; }
                    xin[(size_t) (at + i)] = (float) v;
                }
            }
            juce::MidiBuffer midi;
            for (int at = 0; at < total; at += 512)
            {
                const int len = std::min (512, total - at); tp.sample = at;
                if (hero) { juce::AudioBuffer<float> hb (std::max (2, hch), len); hb.clear(); for (int c = 0; c < std::min (2, hb.getNumChannels()); ++c) hb.copyFrom (c, 0, hv.data() + at, len); midi.clear(); hero->processBlock (hb, midi); }
                juce::AudioBuffer<float> b (r.chans, len); b.clear();
                for (int c = 0; c < inCh; ++c) b.copyFrom (c, 0, xin.data() + at, len);
                if (viaSc) for (int c = inCh; c < r.chans; ++c) b.copyFrom (c, 0, hv.data() + at, len);
                midi.clear(); r.p->processBlock (b, midi);
                std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, yout.data() + at);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            const int lat = juce::jlimit (0, 48000, r.p->getLatencySamples()), onset = gap * hits - gap / 2 + lat;
            float pk = 0; int pkAt = 0; for (int i = onset; i < onset + (int) (sr * 0.4); ++i) if (std::abs (yout[(size_t) i]) > pk) { pk = std::abs (yout[(size_t) i]); pkAt = i - onset; }
            juce::String det; det << "   " << names[s] << ": latency " << lat << ", peak " << juce::String (20 * std::log10 (std::max (1e-9f, pk)), 1) << " dBFS at +" << juce::String (1000.0 * pkAt / sr, 2) << " ms |";
            const double edges[] = { 0, 0.5, 1, 2, 5, 10, 20, 50 };
            for (int e = 0; e + 1 < 8; ++e)
            {
                float m = 0; for (int i = onset - (int) (sr * edges[e + 1] / 1000); i < onset - (int) (sr * edges[e] / 1000); ++i) m = std::max (m, std::abs (yout[(size_t) i]));
                det << " " << juce::String (edges[e], 1) << "-" << juce::String (edges[e + 1], 0) << " ms " << (m > 0 ? juce::String (20 * std::log10 (m / pk), 0) : juce::String ("-")) << " |";
            }
            std::printf ("%s\n", det.toRawUTF8());
        }
        if (hero) hero->releaseResources();
    }
    if (only == "render")
    {   // RENDER (only when asked): a raw mono 32-bit float file (ND_IN, 48 kHz) through the plugin with ND_PHASE_SET's settings, written
        // to ND_OUT lined up by the reported latency (the same length). For measuring real material; nothing is judged here.
        const char* inPath = std::getenv ("ND_IN"); const char* outPath = std::getenv ("ND_OUT");
        if (inPath == nullptr || outPath == nullptr) { std::printf ("render: set ND_IN and ND_OUT\n"); return 1; }
        std::vector<float> xin; { juce::MemoryBlock mb; juce::File (inPath).loadFileAsData (mb); xin.resize (mb.getSize() / sizeof (float)); std::memcpy (xin.data(), mb.getData(), xin.size() * sizeof (float)); }
        const double sr = 48000; r.make (sr, 512);
        if (const char* set = std::getenv ("ND_PHASE_SET"))
            for (auto& kv : juce::StringArray::fromTokens (set, ",", ""))
                for (auto* prm : params)
                    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); w != nullptr && w->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const int inCh = r.p->getMainBusNumInputChannels();
        int lat = juce::jlimit (0, 96000, r.p->getLatencySamples());
        const int total = (int) xin.size() + 96000; std::vector<float> y ((size_t) total, 0.0f); juce::MidiBuffer midi;
        for (int at = 0; at < total; at += 512)
        {
            const int len = std::min (512, total - at); juce::AudioBuffer<float> b (r.chans, len); b.clear();
            for (int c = 0; c < inCh; ++c) for (int i = 0; i < len; ++i) if (at + i < (int) xin.size()) b.setSample (c, i, xin[(size_t) (at + i)]);
            tp.sample = at; midi.clear(); r.p->processBlock (b, midi);
            std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, y.data() + at);
            if (at == 0) { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); lat = juce::jlimit (0, 96000, r.p->getLatencySamples()); }
        }
        juce::FileOutputStream os { juce::File (outPath) }; os.setPosition (0); os.truncate();
        os.write (y.data() + lat, xin.size() * sizeof (float));
        std::printf ("render: %d samples, latency %d\n", (int) xin.size(), lat);
    }
    if (only == "prering")
    {   // PRE-RINGING (not in the default run): sound that comes out BEFORE a hit. Linear-phase filters ring on both sides of a
        // hit; when their bands are treated differently, the ringing before the hit no longer cancels. Isolated hits after
        // silence, the output lined up by the reported latency: the strongest sound before the hit (dB under the hit's peak),
        // and how early anything above -60 dB under the peak starts. ND_PHASE_SET applies here too.
        const double sr = 48000; r.make (sr, 512);
        if (const char* set = std::getenv ("ND_PHASE_SET"))
            for (auto& kv : juce::StringArray::fromTokens (set, ",", ""))
                for (auto* prm : params)
                    if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); w != nullptr && w->getParameterID() == kv.upToFirstOccurrenceOf ("=", false, false))
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) { rp->setValueNotifyingHost (rp->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue())); std::printf ("   (set %s = %s)\n", kv.toRawUTF8(), rp->getCurrentValueAsText().toRawUTF8()); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const int inCh = r.p->getMainBusNumInputChannels();
        const double pi = juce::MathConstants<double>::pi;
        const char* names[] = { "kick", "snare", "hat", "click", "plosive" };
        const int hits = 4, gap = (int) (sr * (std::getenv ("ND_PRE_GAP") != nullptr ? std::atof (std::getenv ("ND_PRE_GAP")) : 1.0));   // a hit each second (ND_PRE_GAP: seconds, for long tails); the last one is measured
        juce::String line; double worstDb = -200, worstMs = 0;
        for (int s = 0; s < 5; ++s)
        {
            const int total = gap * (hits + 1); std::vector<float> xin ((size_t) total, 0.0f), yout ((size_t) total, 0.0f);
            juce::Random nr (99);
            for (int h = 0; h < hits; ++h)
            {
                const int at = gap * (h + 1) - gap / 2;
                for (int i = 0; i < (int) (sr * 0.4); ++i)
                {
                    const double t = i / sr; double v = 0;
                    if (s == 0) v = 0.8 * std::exp (-t * 14) * std::sin (2 * pi * (48 * t + 70.0 / 40 * (1 - std::exp (-40 * t))));
                    else if (s == 1) v = 0.5 * std::exp (-t * 30) * std::sin (2 * pi * 190 * t) + 0.4 * std::exp (-t * 22) * (nr.nextFloat() * 2 - 1);
                    else if (s == 2) { static double prev = 0; const double n = nr.nextFloat() * 2 - 1; v = 0.5 * std::exp (-t * 90) * (n - prev); prev = n; }   // (noise, differenced: the top)
                    else if (s == 3) v = i == 0 ? 0.7 : 0.0;
                    else
                    {   // a "p": a low thump of air and a short burst of breath, then the voiced vowel (a 147 Hz buzz)
                        const double thump = 0.6 * std::exp (-t * 35) * std::sin (2 * pi * 60 * t * (1 + 0.5 * std::exp (-t * 30)));
                        const double breath = 0.15 * std::exp (-t * 120) * (nr.nextFloat() * 2 - 1);
                        double vow = 0; if (t > 0.03) { const double a = 0.3 * std::min (1.0, (t - 0.03) / 0.02); for (int h = 1; h < 30; ++h) vow += std::sin (2 * pi * 147 * h * t) / std::pow (h, 1.2); vow *= a / 3.0; }
                        v = thump + breath + vow;
                    }
                    xin[(size_t) (at + i)] = (float) v;
                }
            }
            juce::MidiBuffer midi;
            for (int at = 0; at < total; at += 512)
            {
                const int len = std::min (512, total - at); juce::AudioBuffer<float> b (r.chans, len); b.clear();
                for (int c = 0; c < inCh; ++c) b.copyFrom (c, 0, xin.data() + at, len);
                tp.sample = at; midi.clear(); r.p->processBlock (b, midi);
                std::copy (b.getReadPointer (0), b.getReadPointer (0) + len, yout.data() + at);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            const int lat = juce::jlimit (0, 48000, r.p->getLatencySamples());
            const int onset = gap * hits - gap / 2 + lat;           // the last hit, where it comes out
            float pk = 0; int pkAt = 0; for (int i = onset; i < std::min (total, onset + (int) (sr * 0.4)); ++i) if (std::abs (yout[(size_t) i]) > pk) { pk = std::abs (yout[(size_t) i]); pkAt = i - onset; }
            {   // the first sound out at all, against where the latency says it should be: a wrong latency would hide pre-ringing
                int first = -1; for (int i = onset - (int) (sr * 0.1); i < onset + (int) (sr * 0.1); ++i) if (std::abs (yout[(size_t) i]) > pk * 1e-4f) { first = i - onset; break; }
                if (std::getenv ("ND_PHASE_DETAIL") != nullptr) std::printf ("   %s: peak %.1f dBFS at +%.2f ms; first sound at %+.2f ms\n", names[s], 20 * std::log10 (std::max (1e-9f, pk)), 1000.0 * pkAt / sr, 1000.0 * first / sr);
            }
            float pre = 0; int earliest = 0; const float floor60 = pk * 0.001f;
            for (int i = onset - (int) (sr * 0.1); i < onset; ++i)
            {
                const float a = std::abs (yout[(size_t) i]); pre = std::max (pre, a);
                if (a > floor60 && earliest == 0) earliest = onset - i;
            }
            const double preDb = 20 * std::log10 (std::max (1e-9f, pre) / std::max (1e-9f, pk)), ms = 1000.0 * earliest / sr;
            if (std::getenv ("ND_PHASE_DETAIL") != nullptr)
            {   // the strongest sound in each stretch before the hit
                juce::String det ("   "); det << names[s] << ":";
                const double edges[] = { 0, 0.5, 1, 2, 5, 10, 20, 50 };
                for (int e = 0; e + 1 < 8; ++e)
                {
                    float m = 0; for (int i = onset - (int) (sr * edges[e + 1] / 1000); i < onset - (int) (sr * edges[e] / 1000); ++i) m = std::max (m, std::abs (yout[(size_t) i]));
                    det << " " << juce::String (edges[e], 1) << "-" << juce::String (edges[e + 1], 0) << " ms " << (m > 0 ? juce::String (20 * std::log10 (m / pk), 0) : juce::String ("-")) << " |";
                }
                std::printf ("%s\n", det.toRawUTF8());
            }
            worstDb = std::max (worstDb, preDb); worstMs = std::max (worstMs, ms);
            line << names[s] << " " << (pre > 0 ? juce::String (preDb, 1) + " dB" : juce::String ("none")) << " (from " << juce::String (ms, 1) << " ms)" << (s < 4 ? ", " : "");
        }
        say (worstDb > -40 ? "PRE" : "ok", "pre-ringing: " + line + " (strongest sound before the hit, under its peak; and how early it starts above -60 dB)");
    }
    r.p.reset(); juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    std::printf ("done: %d finding(s)\n", findings);
    return 0;
}
