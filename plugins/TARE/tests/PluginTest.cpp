// TARE as a host sees it. Built with -DTARE_TESTS=ON; prints one line per check and ends with ALL OK or the number that failed.
#include "PluginEditor.h"
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }
struct Head : juce::AudioPlayHead { bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); i.setBpm (120.0); i.setTimeInSeconds (1.0); return i; } };
static juce::AudioBuffer<float> noise (int n, int seed, float amp = 0.25f) { juce::AudioBuffer<float> b (2, n); juce::Random r (seed); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, amp * (r.nextFloat() * 2 - 1)); return b; }
static juce::AudioBuffer<float> tone (int n, double sr, double hz, double db) { juce::AudioBuffer<float> b (2, n); const double a = std::pow (10.0, db / 20.0); for (int i = 0; i < n; ++i) { const float v = (float) (a * std::sin (2 * juce::MathConstants<double>::pi * hz * i / sr)); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
static juce::AudioBuffer<float> run (TareProcessor& p, const juce::AudioBuffer<float>& in, int block = 512, bool bypassed = false)
{
    juce::AudioBuffer<float> out; out.makeCopyOf (in); juce::MidiBuffer m;
    for (int s = 0; s < out.getNumSamples(); s += block) { juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), out.getNumChannels(), s, juce::jmin (block, out.getNumSamples() - s)); if (bypassed) p.processBlockBypassed (blk, m); else p.processBlock (blk, m); }
    return out;
}
static bool same (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int shift = 0)
{ for (int c = 0; c < a.getNumChannels(); ++c) for (int i = shift; i < a.getNumSamples(); ++i) if (a.getSample (c, i - shift) != b.getSample (c, i)) return false; return true; }
static double rmsDb (const juce::AudioBuffer<float>& b, int from, int to, int ch = 0) { double e = 0; for (int i = from; i < to; ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i); return 10.0 * std::log10 (e / juce::jmax (1, to - from) + 1e-30); }
static void pump (int ms = 250) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init; const double sr = 48000;

    {   // fresh from the box: the output is the input, bit for bit, and no latency
        bool ok = true; for (double rate : { 44100.0, 48000.0, 96000.0 }) for (int block : { 32, 512, 2048 }) { TareProcessor p; p.prepareToPlay (rate, block); const auto in = noise (30000, 1, 0.9f); ok = ok && same (in, run (p, in, block)) && p.getLatencySamples() == 0; }
        check (ok, "default: bit-identical to the input at 44.1, 48 and 96 kHz, blocks of 32 to 2048, latency 0");
    }
    {   // the state
        TareProcessor a; a.prepareToPlay (sr, 512); a.setParam ("trim", -3.5f); a.setParam ("width", 140); a.setParam ("bassOn", 1); a.setParam ("bassMode", 3); a.setParam ("lowCut", 60); a.setParam ("delay", 2.5f); a.setParam ("role", 2); a.setParam ("pair", 5); a.setParam ("polR", 1);
        a.monitor.store (4); a.dim.store (true); a.hearLows.store (true);
        juce::MemoryBlock mb; a.getStateInformation (mb); TareProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); b.prepareToPlay (sr, 512);
        a.monitor.store (0); a.dim.store (false); a.hearLows.store (false);
        const auto in = noise (40000, 2); const auto oa = run (a, in), ob = run (b, in);
        check (std::abs (b.param ("trim") + 3.5f) < 1e-4f && (int) b.param ("pair") == 5 && (int) b.param ("role") == 2 && b.monitor.load() == 0 && ! b.dim.load() && ! b.hearLows.load() && same (oa, ob),
               "state: every setting comes back and sounds the same; MONITOR, DIM and HEAR are not saved");
        TareProcessor c; const char junk[] = "this is not a state"; c.setStateInformation (junk, sizeof (junk)); c.setStateInformation (nullptr, 0); c.prepareToPlay (sr, 512);
        check (same (in, run (c, in)), "damaged state data is ignored");
    }
    {   // bypass, and "earlier"
        TareProcessor p; p.prepareToPlay (sr, 512); p.setParam ("width", 0); p.setParam ("gain", -6); const auto in = noise (20000, 3);
        check (same (in, run (p, in, 512, true)), "host bypass: the untouched sound");
        TareProcessor q; q.setParam ("delay", -5.0f); q.prepareToPlay (sr, 512); const auto o = run (q, in); const int lat = q.getLatencySamples();
        check (lat == 240 && same (in, o) && same (in, run (q, in, 512, true), 240), "DELAY -5 ms: 240 samples of latency reported, nothing delayed inside (the DAW moves the track); bypassed, the sound is 240 samples late, so nothing jumps");
        TareProcessor r; r.setParam ("delay", 3.0f); r.prepareToPlay (sr, 512); const auto o2 = run (r, in);
        check (r.getLatencySamples() == 0 && same (in, o2, 144), "DELAY +3 ms: the sound comes 144 samples later, no latency reported");
    }
    {   // TARE
        Head head; TareProcessor p; p.setPlayHead (&head); p.prepareToPlay (sr, 512);
        p.startTare(); run (p, tone ((int) (4 * sr), sr, 997, -30.0)); const bool was = p.isTaring(); p.finishTare(); run (p, tone (2048, sr, 997, -30.0)); pump();
        const float t1 = p.param ("trim"); run (p, tone ((int) (5 * sr), sr, 997, -30.0)); const float after = p.engine.meters.weighLufs.load();
        check (was && ! p.isTaring() && std::abs (t1 - 12.0f) < 0.15f && std::abs (after + 18.0f) < 0.15f && p.tareNote() == 1, "TARE: a track at -30 LUFS, target -18: TRIM becomes " + juce::String (t1, 1) + " dB and the scale then reads " + juce::String (after, 1) + " LUFS");
        p.startTare(); const float during = p.param ("trim"); run (p, tone ((int) (4 * sr), sr, 997, -30.0)); const float lvl = p.engine.meters.weighLufs.load(); p.finishTare(); run (p, tone (2048, sr, 997, -30.0)); pump();
        check (during == 0.0f && std::abs (lvl + 30.0f) < 0.2f, "TARE pressed again: TRIM goes back to 0 dB and the track is weighed as it comes in (the scale reads " + juce::String (lvl, 1) + " LUFS while it listens)");
        check (std::abs (p.param ("trim") - t1) < 0.15f, "TARE a second time on the same track gives the same TRIM (" + juce::String (p.param ("trim"), 1) + " dB)");
        p.startTare(); run (p, tone ((int) (4 * sr), sr, 997, -24.0)); p.finishTare(); run (p, tone (2048, sr, 997, -24.0)); pump();
        check (std::abs (p.param ("trim") - 6.0f) < 0.15f, "TARE again after the track got 6 dB louder: TRIM becomes " + juce::String (p.param ("trim"), 1) + " dB");
        p.undo.undo(); pump(); check (std::abs (p.param ("trim") - t1) < 0.15f, "UNDO after that brings the TRIM before it back in one step (" + juce::String (p.param ("trim"), 1) + " dB)");
        p.startTare(); run (p, tone (2048, sr, 997, -200.0)); p.finishTare(); run (p, tone (2048, sr, 997, -200.0)); pump();
        check (std::abs (p.param ("trim") - t1) < 0.15f && p.tareNote() == 2, "TARE with nothing playing: the old TRIM is back (" + juce::String (p.param ("trim"), 1) + " dB)");
        p.undo.undo(); p.undo.undo(); check (std::abs (p.param ("trim")) < 0.01f || std::abs (p.param ("trim") - t1) < 0.2f, "UNDO takes a TARE back (TRIM " + juce::String (p.param ("trim"), 1) + " dB)");

        TareProcessor q; q.setPlayHead (&head); q.prepareToPlay (sr, 512); q.setParam ("meter", 0); q.setParam ("target", -6);
        q.startTare(); run (q, tone ((int) (3 * sr), sr, 200, -20.0)); head.on = false; run (q, tone (4096, sr, 200, -20.0)); pump(); head.on = true;
        check (! q.isTaring() && std::abs (q.param ("trim") - 14.0f) < 0.1f, "PEAK mode, target -6: a track peaking at -20 gets TRIM " + juce::String (q.param ("trim"), 1) + " dB; stopping the song ends the listening");
        TareProcessor s; s.setPlayHead (&head); s.prepareToPlay (sr, 512); s.startTare(); { juce::AudioBuffer<float> z (2, 96000); z.clear(); run (s, z); } s.finishTare(); run (s, tone (1024, sr, 200, -120.0)); pump();
        check (s.tareNote() == 2 && s.param ("trim") == 0.0f, "TARE on silence: TRIM is left alone and the window says nothing was heard");
        TareProcessor u; u.setPlayHead (&head); u.prepareToPlay (sr, 512); u.startTare(); run (u, tone ((int) (3 * sr), sr, 997, -70.0)); u.finishTare(); run (u, tone (1024, sr, 997, -70.0)); pump();
        check (u.param ("trim") <= 24.0f && u.param ("trim") >= -24.0f, "TARE on a very quiet track stays inside TRIM's range (" + juce::String (u.param ("trim"), 1) + " dB)");
    }
    {   // MATCH PAIR: BEFORE -> a chain that turns the track down 5 dB and changes its tone -> AFTER
        TareProcessor before, after; before.prepareToPlay (sr, 512); after.prepareToPlay (sr, 512); before.setParam ("role", 1); after.setParam ("role", 2); before.setParam ("pair", 3); after.setParam ("pair", 3);
        juce::MidiBuffer m; juce::Random r (8); float lp = 0; double inE = 0, outE = 0; const float chain = juce::Decibels::decibelsToGain (-5.0f);
        auto go = [&] (double secs, bool measure) { for (int b = 0; b < (int) (secs * sr / 512); ++b) { juce::AudioBuffer<float> buf (2, 512); for (int i = 0; i < 512; ++i) { lp += 0.3f * ((r.nextFloat() * 2 - 1) * 0.3f - lp); buf.setSample (0, i, lp); buf.setSample (1, i, lp); }
            before.processBlock (buf, m); if (measure) inE += buf.getRMSLevel (0, 0, 512); buf.applyGain (chain); after.processBlock (buf, m); if (measure) outE += buf.getRMSLevel (0, 0, 512); } };
        go (12.0, false); const float m1 = after.matchDb(); go (2.0, true); const double diff = 20.0 * std::log10 (outE / inE);
        check (after.matchLinked() && std::abs (m1 - 5.0f) < 0.3f && std::abs (diff) < 0.3, "MATCH PAIR: a chain that loses 5 dB: AFTER adds " + juce::String (m1, 2) + " dB, and what leaves it is " + juce::String (diff, 2) + " dB from what went in");
        check (after.chainOk.load() && std::abs (after.chainPeak.load()) < 0.3f, "MATCH PAIR PEAK: a chain that only turns the level down raises no peaks (" + juce::String (after.chainPeak.load(), 2) + " dB)");
        {   // a chain that clips the peaks off: AFTER says the peaks came down against the loudness
            TareProcessor b2, a2; b2.prepareToPlay (sr, 512); a2.prepareToPlay (sr, 512); b2.setParam ("role", 1); a2.setParam ("role", 2); b2.setParam ("pair", 6); a2.setParam ("pair", 6);
            for (int b = 0; b < (int) (12.0 * sr / 512); ++b) { juce::AudioBuffer<float> buf (2, 512); for (int i = 0; i < 512; ++i) { lp += 0.3f * ((r.nextFloat() * 2 - 1) * 0.3f - lp); buf.setSample (0, i, lp); buf.setSample (1, i, lp); }
                b2.processBlock (buf, m); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, juce::jlimit (-0.04f, 0.04f, buf.getSample (c, i))); a2.processBlock (buf, m); }
            check (a2.chainOk.load() && a2.chainPeak.load() < -1.0f, "MATCH PAIR PEAK: a chain that clips the peaks shows them " + juce::String (a2.chainPeak.load(), 2) + " dB lower against the loudness");
        }
        after.setParam ("hold", 1); const float held = after.matchDb(); for (int b = 0; b < 400; ++b) { juce::AudioBuffer<float> buf (2, 512); for (int i = 0; i < 512; ++i) { const float v = 0.02f * (r.nextFloat() * 2 - 1); buf.setSample (0, i, v); buf.setSample (1, i, v); } before.processBlock (buf, m); buf.applyGain (0.1f); after.processBlock (buf, m); }
        check (after.matchDb() == held, "HOLD: the matching gain stays at " + juce::String (held, 2) + " dB whatever comes next");
        juce::MemoryBlock mb; after.getStateInformation (mb); TareProcessor again; again.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (again.matchDb() - held) < 1e-4f, "the held gain is saved with the project");
        after.setParam ("hold", 0); after.setParam ("pair", 4); go (1.0, false);
        check (! after.matchLinked(), "another pair number: no partner, and the window says so");
        after.setParam ("role", 0); go (0.2, false); check (after.matchDb() == 0.0f, "MATCH PAIR off: no gain");
    }
    {   // DIFFERENCE: BEFORE -> a chain -> AFTER. The reading is checked against the same sum done on the whole signal with the chain's true delay
        struct Bq { double b0, b1, b2, a1, a2, z1[2] {}, z2[2] {}; float run (int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return (float) y; } };
        auto bell = [sr] (double f, double q, double db) { const double A = std::pow (10, db / 40), w = 2 * juce::MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al / A;
            return Bq { (1 + al * A) / a0, -2 * std::cos (w) / a0, (1 - al * A) / a0, -2 * std::cos (w) / a0, (1 - al / A) / a0 }; };
        double louderGot = 0, louderWant = 0; float midsTone = 0;
        auto trial = [&] (int pair, int lag, double eqDb, float& reading, double& expect, float& found, double& heardDb)
        {
            TareProcessor before, after; before.prepareToPlay (sr, 512); after.prepareToPlay (sr, 512);
            before.setParam ("role", 1); after.setParam ("role", 2); before.setParam ("pair", (float) pair); after.setParam ("pair", (float) pair);
            const int n = 512 * (int) (sr * 14 / 512); juce::Random r (pair); std::vector<float> src ((size_t) n * 2), out ((size_t) n * 2); double lp[2] {};
            for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) { lp[c] = 0.9 * lp[c] + 0.1 * (r.nextFloat() * 2 - 1); src[(size_t) (2 * i + c)] = (float) (0.15 * (r.nextFloat() * 2 - 1) + 1.2 * lp[c]); }
            Bq eq = bell (1000, 1.0, eqDb); std::vector<float> dl ((size_t) (2 * lag + 2), 0.0f); int dp = 0; juce::MidiBuffer mb; const float g = (float) std::pow (10, -5.0 / 20);
            juce::AudioBuffer<float> blk (2, 512); double eIn = 0, eHeard = 0;
            for (int at = 0; at < n; at += 512)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) blk.setSample (c, i, src[(size_t) (2 * (at + i) + c)]);
                before.processBlock (blk, mb);
                for (int i = 0; i < 512; ++i) { float v[2]; for (int c = 0; c < 2; ++c) v[c] = eq.run (c, g * blk.getSample (c, i));
                    if (lag > 0) for (int c = 0; c < 2; ++c) { const float o = dl[(size_t) (2 * dp + c)]; dl[(size_t) (2 * dp + c)] = v[c]; v[c] = o; }
                    if (lag > 0) dp = (dp + 1) % lag;
                    for (int c = 0; c < 2; ++c) { blk.setSample (c, i, v[c]); out[(size_t) (2 * (at + i) + c)] = v[c]; } }
                if (at > (int) sr * 11) after.hearDiff.store (true);
                after.processBlock (blk, mb);
                if (at > (int) sr * 11 + 4096) for (int i = 0; i < 512; ++i) { eHeard += (double) blk.getSample (0, i) * blk.getSample (0, i); eIn += (double) src[(size_t) (2 * (at + i))] * src[(size_t) (2 * (at + i))]; }
                if (at % (int) sr < 512) juce::Thread::sleep (320);           // the search runs on its own thread, every quarter second
            }
            reading = after.diff->diffDb.load(); found = after.diff->delay.load(); heardDb = 10 * std::log10 (std::max (eHeard, 1e-30) / eIn);
            // the reference: the whole stretch AFTER measured, BEFORE moved by the true delay, the same loudness match
            const int from = (int) sr * 3, len = n - from - 4096; int N = 1; while (N < len) N <<= 1;
            std::vector<tdiff::cd> A ((size_t) N), B ((size_t) N);
            for (int i = 0; i < len; ++i) { A[(size_t) i] = { out[(size_t) (2 * (from + i))], out[(size_t) (2 * (from + i) + 1)] }; B[(size_t) i] = { src[(size_t) (2 * (from + i - lag))], src[(size_t) (2 * (from + i - lag) + 1)] }; }
            tdiff::Fft f; f.init (N); f.run (A.data(), false); f.run (B.data(), false); double saa = 0, sbb = 0, sab = 0, ka = 0, kb = 0;
            for (int k = 0; k < N; ++k) { const double kw = tdiff::kWeightPower (std::max (1.0, (k <= N / 2 ? k : N - k) * sr / N), sr);
                saa += std::norm (A[(size_t) k]); sbb += std::norm (B[(size_t) k]); sab += (A[(size_t) k] * std::conj (B[(size_t) k])).real(); ka += kw * std::norm (A[(size_t) k]); kb += kw * std::norm (B[(size_t) k]); }
            const double gg = std::sqrt (kb / ka); louderGot = after.diff->louderDb(); louderWant = -20 * std::log10 (gg); midsTone = after.diff->toneDb[1].load(); expect = 10 * std::log10 (std::max (1e-30, gg * gg * saa - 2 * gg * sab + sbb) / sbb);
        };
        float rd, fd; double ex, hd;
        trial (7, 300, -2.0, rd, ex, fd, hd);
        check (std::abs (rd - ex) < 0.3 && std::abs (fd - 300.0f) < 0.05f, "DIFFERENCE: a chain that turns down 5 dB, cuts 2 dB at 1 kHz and is 300 samples late reads " + juce::String (rd, 2) + " dB; the whole signal with the true delay gives " + juce::String (ex, 2) + " dB (delay found " + juce::String (fd, 2) + ")");
        check (std::abs (hd - ex) < 1.5, "HEAR DIFF plays what is left at that level: " + juce::String (hd, 1) + " dB against " + juce::String (ex, 1) + " dB");
        check (std::abs (louderGot - louderWant) < 0.1 && midsTone < -0.2f, "DIFFERENCE: LOUDER reads " + juce::String (louderGot, 2) + " dB (the whole signal: " + juce::String (louderWant, 2) + " dB); the 1 kHz cut shows as MIDS " + juce::String (midsTone, 2) + " dB");
        trial (8, 1234, 0.0, rd, ex, fd, hd);
        check (rd < -60.0f && hd < -60.0 && std::abs (fd - 1234.0f) < 0.05f, "DIFFERENCE: a chain that only turns down and is 1234 samples late reads " + juce::String (rd, 1) + " dB (unchanged), and HEAR DIFF is " + juce::String (hd, 1) + " dB under the track");
    }
    {   // FLIP CHECK through the sidechain
        TareProcessor p; auto lay = p.getBusesLayout(); lay.inputBuses.set (1, juce::AudioChannelSet::stereo()); const bool laid = p.setBusesLayout (lay); p.prepareToPlay (sr, 512); p.flipWanted.store (true);
        juce::Random r (4); std::vector<float> src ((size_t) (4 * sr) + 1000); float lp = 0; for (auto& v : src) { lp += 0.2f * ((r.nextFloat() * 2 - 1) * 0.5f - lp); v = lp; }
        juce::MidiBuffer m; auto feed = [&] (double secs) { static int pos = 300; for (int b = 0; b < (int) (secs * sr / 512); ++b) { juce::AudioBuffer<float> buf (4, 512);
            for (int i = 0; i < 512; ++i, ++pos) { if (pos + 400 >= (int) src.size()) pos = 300; const float me = src[(size_t) pos], other = -0.9f * src[(size_t) (pos - 61)]; buf.setSample (0, i, me); buf.setSample (1, i, me); buf.setSample (2, i, other); buf.setSample (3, i, other); }
            p.processBlock (buf, m); } };
        feed (1.0); pump (300);
        const bool found = p.flipValid.load() && p.flipFlip.load() && p.flipLag.load() == 61; const float fuller = p.flipGainDb.load();
        p.applyFlip(); pump (50); const float d = p.param ("delay"); feed (1.0); pump (300);
        check (laid && found && fuller > 2.5f && p.param ("polL") > 0.5f && p.param ("polR") > 0.5f && std::abs (d - 61.0f * 1000.0f / (float) sr) < 0.011f && p.flipIsApplied(),
               "FLIP CHECK: the other track is flipped and 61 samples behind: found (" + juce::String (fuller, 1) + " dB fuller); APPLY flips both sides and sets DELAY to " + juce::String (d, 2) + " ms; then there is nothing more to gain");
    }
    {   // presets, A | B
        TareProcessor p; p.prepareToPlay (sr, 512); p.setParam ("trim", 4); p.setParam ("gain", -2); p.setParam ("role", 1); p.setParam ("muteStop", 1); bool kept = true, finite = true;
        for (int i = 0; i < tare::kNumPresets; ++i) { p.applyPreset (i); kept = kept && p.param ("trim") == 4.0f && p.param ("gain") == -2.0f && (int) p.param ("role") == 1; p.setParam ("muteStop", 0);
            const auto o = run (p, noise (20000, 10 + i)); for (int k = 0; k < o.getNumSamples(); ++k) finite = finite && std::isfinite (o.getSample (0, k)) && std::isfinite (o.getSample (1, k)); }
        p.applyPreset (0); p.setParam ("trim", 0); p.setParam ("gain", 0); p.setParam ("role", 0); run (p, noise (24000, 76));      // (the last preset's stages fade out first)
        check (kept && finite && same (noise (5000, 77), run (p, noise (5000, 77))), juce::String (tare::kNumPresets) + " presets: none touches TRIM, GAIN or MATCH PAIR; the first one is transparent again");
        TareProcessor q; q.prepareToPlay (sr, 512); q.setParam ("width", 50); q.switchAB(); q.setParam ("width", 150); q.switchAB(); const float a = q.param ("width"); q.switchAB(); const float b = q.param ("width");
        check (std::abs (a - 50) < 0.01f && std::abs (b - 150) < 0.01f, "A | B keeps two settings");
    }
    {   // mono tracks, mono in and stereo out, bad input, big blocks, mute on stop
        TareProcessor p; auto lay = p.getBusesLayout(); lay.inputBuses.set (0, juce::AudioChannelSet::mono()); lay.outputBuses.set (0, juce::AudioChannelSet::mono()); const bool mono = p.setBusesLayout (lay); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> in (1, 20000); juce::Random r (5); for (int i = 0; i < 20000; ++i) in.setSample (0, i, 0.3f * (r.nextFloat() * 2 - 1)); const auto o = run (p, in);
        p.setParam ("trim", -6.0f); const auto o2 = run (p, in);
        check (mono && same (in, o) && std::abs (rmsDb (o2, 10000, 20000) - rmsDb (in, 10000, 20000) + 6.0) < 0.01, "a mono track: transparent by default, TRIM works");
        TareProcessor q; auto l2 = q.getBusesLayout(); l2.inputBuses.set (0, juce::AudioChannelSet::mono()); const bool ms = q.setBusesLayout (l2); q.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b2 (2, 4096); for (int i = 0; i < 4096; ++i) { b2.setSample (0, i, in.getSample (0, i)); b2.setSample (1, i, 0.123f); } juce::MidiBuffer m; q.processBlock (b2, m); bool both = true; for (int i = 0; i < 4096; ++i) both = both && b2.getSample (1, i) == in.getSample (0, i) && b2.getSample (0, i) == in.getSample (0, i);
        check (ms && both, "mono in, stereo out: the one signal on both sides");
        TareProcessor n; n.prepareToPlay (sr, 512); n.setParam ("bassOn", 1); n.setParam ("lowCut", 100); n.setParam ("dc", 1); auto bad = noise (4096, 6); bad.setSample (0, 100, std::numeric_limits<float>::quiet_NaN()); bad.setSample (1, 200, std::numeric_limits<float>::infinity());
        const auto ob = run (n, bad); bool fin = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < 4096; ++i) fin = fin && std::isfinite (ob.getSample (c, i));
        check (fin, "a NaN and an infinity coming in: the output stays finite");
        TareProcessor big; big.prepareToPlay (sr, 64); const auto ib = noise (60000, 7); check (same (ib, run (big, ib, 16384)), "blocks far bigger than announced: still transparent");
        Head head; TareProcessor s; s.setPlayHead (&head); s.prepareToPlay (sr, 512); s.setParam ("muteStop", 1); const auto t = tone ((int) sr, sr, 440, -12.0); const auto playing = run (s, t); head.on = false; const auto stopped = run (s, t);
        check (same (t, playing) && rmsDb (stopped, 24000, 48000) < -150.0, "MUTE ON STOP: untouched while the song plays, silent when it is stopped");
    }
    {   // the window: opens, draws in both looks, help, closes while audio runs; the aids switch off with it
        TareProcessor p; p.prepareToPlay (sr, 512); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* te = dynamic_cast<TareEditor*> (ed.get());
        p.monitor.store (2); p.dim.store (true); run (p, noise (20000, 9)); pump (200);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); p.setDarkLook (true); pump (100); auto img2 = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); p.setDarkLook (false);
        te->ui.setHelp (true); pump (50); te->ui.setHelp (false);
        const bool looks = img.getPixelAt (5, 5) != img2.getPixelAt (5, 5) && img.getWidth() == 960 && img.getHeight() == 668; const juce::String note = te->ui.noteText();
        ed.reset(); check (looks && note.isNotEmpty() && p.monitor.load() == 0 && ! p.dim.load() && ! p.flipWanted.load(), "the window: 960 x 668, light and dark differ, help opens; closing it switches MONITOR, DIM and FLIP CHECK's listening off");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails);
    return fails ? 1 : 0;
}
