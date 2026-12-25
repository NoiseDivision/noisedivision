// SPOTLIGHT engine checks (no UI). SpotTest [vocal.wav]
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "LevelMatch.h"

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

static juce::AudioBuffer<float> voice (double sr, double secs)
{   // a sung-like test voice: harmonics on a moving pitch, formant-ish filtering, phrases with gaps, and sibilant bursts
    const int n = (int) (sr * secs); juce::AudioBuffer<float> b (2, n); juce::Random rnd (7);
    double ph = 0; spot::Biquad f1, f2, hs; f1.bp (sr, 700, 2); f2.bp (sr, 2400, 3); hs.hp (sr, 6000);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, phrase = std::fmod (t, 2.4);
        const double env = phrase < 1.7 ? std::min (1.0, phrase * 20) * std::min (1.0, (1.7 - phrase) * 12) * (0.6 + 0.4 * std::sin (t * 9)) : 0;
        const double semis[4] = { 0, 3.3, 6.8, 4.9 }; const double f = 196 * std::pow (2.0, (semis[(int) (t / 0.6) % 4] + 0.25 * std::sin (t * 34)) / 12);
        ph += f / sr; ph -= std::floor (ph);
        double s = 0; for (int h = 1; h < 24; ++h) s += std::sin (2 * spot::kPi * ph * h) / h;
        double v = (0.5 * s + 2.5 * f1.run (0, s) + 2.0 * f2.run (0, s)) * 0.12 * env;
        const double ss = std::fmod (t, 0.6) > 0.52 && phrase < 1.7 ? 1 : 0;
        v = v * (1 - 0.8 * ss) + hs.run (0, rnd.nextDouble() * 2 - 1) * 0.12 * ss;
        v += (rnd.nextDouble() * 2 - 1) * 0.0004;
        b.setSample (0, i, (float) v); b.setSample (1, i, (float) v);
    }
    return b;
}
static juce::AudioBuffer<float> run (SpotlightProcessor& p, const juce::AudioBuffer<float>& in, double sr, int block = 512)
{
    juce::AudioBuffer<float> out; out.makeCopyOf (in); juce::MidiBuffer m; p.prepareToPlay (sr, block);
    for (int s = 0; s < out.getNumSamples(); s += block) { juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, s, juce::jmin (block, out.getNumSamples() - s)); p.processBlock (blk, m); }
    return out;
}
static double rmsDb (const juce::AudioBuffer<float>& b, int from, int to) { double e = 0; for (int i = from; i < to; ++i) e += b.getSample (0, i) * b.getSample (0, i); return 10 * std::log10 (e / std::max (1, to - from) + 1e-20); }
static double lufs (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from, double sr)
{   // loudness of b against a (dB), K-weighted, over the sung parts
    LevelMatcher m; m.prepare (sr); const int n = a.getNumSamples() - from;
    juce::AudioBuffer<float> x (2, 512), y (2, 512); double last = 0;
    // one long average: feed in blocks, the matcher's gain is dry/wet
    LevelMatcher lm; lm.prepare (sr);
    for (int s = from; s + 512 <= from + n; s += 512) lm.analyse (a.getReadPointer (0, s), a.getReadPointer (1, s), b.getReadPointer (0, s), b.getReadPointer (1, s), 512);
    (void) last; return -lm.getGainDb();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; auto in = voice (sr, 12.0);
    if (argc > 1)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (juce::File (argv[1])) })
        { in.setSize (2, (int) r->lengthInSamples); r->read (&in, 0, in.getNumSamples(), 0, true, true); if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, in.getNumSamples()); std::printf ("using %s\n", argv[1]); }
    }
    const int n = in.getNumSamples();

    {   // 1. the knob at 0 is the dry voice, delayed by the reported latency
        SpotlightProcessor p; p.setParam ("amount", 0); auto out = run (p, in, sr); const int lat = p.getLatencySamples(); double worst = 0;
        for (int i = lat; i < n; ++i) worst = std::max (worst, (double) std::abs (out.getSample (0, i) - in.getSample (0, i - lat)));
        check (worst < 1e-6, "amount 0 nulls against the input (worst " + juce::String (20 * std::log10 (worst + 1e-12), 1) + " dB, latency " + juce::String (lat) + ")");
        SpotlightProcessor q; q.setParam ("amount", 0); q.setParam ("live", 1); auto o2 = run (q, in, sr); worst = 0;
        for (int i = 0; i < n; ++i) worst = std::max (worst, (double) std::abs (o2.getSample (0, i) - in.getSample (0, i)));
        check (q.getLatencySamples() == 0 && worst < 1e-6, "LIVE: no latency, and amount 0 still nulls");
    }
    {   // 2. reported latency = measured latency with the chain working (cross-correlate the envelope)
        SpotlightProcessor p; p.loadPreset (4); p.setParam ("amount", 60); auto out = run (p, in, sr); const int lat = p.getLatencySamples();
        double best = -1; int bestLag = 0;
        for (int lag = 0; lag < lat + 2400; lag += 4) { double c = 0; for (int i = (int) sr; i < n - lat - 2400; i += 3) c += in.getSample (0, i) * out.getSample (0, i + lag); if (c > best) { best = c; bestLag = lag; } }
        check (std::abs (bestLag - lat) <= 48, "latency reported " + juce::String (lat) + ", measured " + juce::String (bestLag) + " samples");
    }
    {   // 3. the same take 24 dB quieter comes out the same, 24 dB quieter
        for (int pr : { 0, 4, 7, 13 })
        {
            SpotlightProcessor a, b; a.loadPreset (pr); b.loadPreset (pr); a.setParam ("amount", 70); b.setParam ("amount", 70);
            juce::AudioBuffer<float> quiet; quiet.makeCopyOf (in); quiet.applyGain (juce::Decibels::decibelsToGain (-24.0f));
            auto oa = run (a, in, sr), ob = run (b, quiet, sr);
            const double d = rmsDb (oa, (int) (4 * sr), n) - rmsDb (ob, (int) (4 * sr), n);
            double diff = 0, ref = 0; for (int i = (int) (4 * sr); i < n; ++i) { const double x = oa.getSample (0, i), y = ob.getSample (0, i) * 15.848932; diff += (x - y) * (x - y); ref += x * x; }
            check (std::abs (d - 24) < 0.5, juce::String (spot::factory()[(size_t) pr].name) + ": level independent (" + juce::String (d, 2) + " dB apart, residual " + juce::String (10 * std::log10 (diff / ref + 1e-12), 1) + " dB)");
        }
    }
    {   // 4. every preset, knob at 50 and 100: loudness within 1 dB of the input with level match on; no clipping; no NaN
        for (int pr = 0; pr < (int) spot::factory().size(); ++pr) for (float amt : { 50.0f, 100.0f })
        {
            SpotlightProcessor p; p.loadPreset (pr); p.setParam ("amount", amt); auto out = run (p, in, sr);
            const double d = lufs (in, out, (int) (6 * sr), sr); const float pk = out.getMagnitude (0, n); bool finite = true;
            for (int i = 0; i < n; ++i) if (! std::isfinite (out.getSample (0, i)) || ! std::isfinite (out.getSample (1, i))) finite = false;
            check (finite && std::abs (d) < 1.0 && pk <= 0.92f, juce::String (spot::factory()[(size_t) pr].name) + " @" + juce::String ((int) amt) + ": loudness " + juce::String (d, 2) + " dB, peak " + juce::String (juce::Decibels::gainToDecibels (pk), 1) + " dBFS");
        }
    }
    {   // 5. tune: a flat note is pulled to pitch (A3 sung 35 cents flat, key A major)
        const int len = (int) (3 * sr); juce::AudioBuffer<float> t (2, len); double ph = 0; const double f = 220.0 * std::pow (2.0, -35.0 / 1200);
        for (int i = 0; i < len; ++i) { ph += f / sr; double s = 0; for (int h = 1; h < 12; ++h) s += std::sin (2 * spot::kPi * ph * h) / h; t.setSample (0, i, (float) (0.1 * s)); t.setSample (1, i, (float) (0.1 * s)); }
        SpotlightProcessor p; p.loadPreset ("HARD TUNE MELODIC"); p.setParam ("amount", 100); p.setParam ("key", 10); p.setParam ("scale", 0); p.setParam ("tWidth", -100); p.setParam ("tSpace", -100); p.setParam ("tHeat", -100);
        auto out = run (p, t, sr);
        // measure the pitch of the last second by zero crossings of the low-passed signal
        spot::Biquad lp; lp.lp (sr, 300); int zc = 0; double prev = 0; const int a = (int) (1.8 * sr), b = (int) (2.8 * sr);
        for (int i = 0; i < len; ++i) { const double y = lp.run (0, lp.run (1, out.getSample (0, i))); if (i > a && i <= b && prev <= 0 && y > 0) ++zc; prev = y; }
        const double got = zc / ((b - a) / sr), cents = 1200 * std::log2 (got / 220.0);
        check (std::abs (cents) < 8, "tune: 35 cents flat comes out " + juce::String (cents, 1) + " cents from A3");
    }
    {   // the room convolver against a direct convolution (a short random response, noise in)
        juce::Random rnd (5); const int len = 3000, nn = 6000; std::vector<float> hl ((size_t) len), hr ((size_t) len), x ((size_t) nn);
        for (int i = 0; i < len; ++i) { hl[(size_t) i] = (rnd.nextFloat() * 2 - 1) * std::exp (-i / 600.0f); hr[(size_t) i] = (rnd.nextFloat() * 2 - 1) * std::exp (-i / 900.0f); }
        for (auto& v : x) v = rnd.nextFloat() * 2 - 1;
        spot::Convolver c; c.build (hl.data(), hr.data(), len); double worst = 0, ref = 0;
        for (int i = 0; i < nn + spot::Convolver::B; ++i)
        {
            double l, r; c.run (i < nn ? x[(size_t) i] : 0.0f, l, r); const int o = i - spot::Convolver::B; if (o < 0) continue;
            double wl = 0, wr = 0; for (int k = std::max (0, o - nn + 1); k < len && k <= o; ++k) { wl += hl[(size_t) k] * x[(size_t) (o - k)]; wr += hr[(size_t) k] * x[(size_t) (o - k)]; }
            worst = std::max ({ worst, std::abs (l - wl), std::abs (r - wr) }); ref = std::max (ref, std::abs (wl));
        }
        check (worst / ref < 1e-4, "room convolver matches a direct convolution (error " + juce::String (20 * std::log10 (worst / ref + 1e-12), 1) + " dB)");
    }
    {   // 6. state round trip, and odd block sizes give the same result
        SpotlightProcessor p; p.loadPreset (9); p.setParam ("amount", 77); p.setParam ("tComp", 30); juce::MemoryBlock mb; p.getStateInformation (mb);
        SpotlightProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.presetIndex() == 9 && std::abs (q.param ("amount") - 77) < 0.01f && std::abs (q.param ("tComp") - 30) < 0.01f, "state round trip");
        auto o1 = run (p, in, sr, 512), o2 = run (q, in, sr, 37); double diff = 0, ref = 0;
        for (int i = (int) (2 * sr); i < n; ++i) { const double x = o1.getSample (0, i), y = o2.getSample (0, i); diff += (x - y) * (x - y); ref += x * x; }
        check (10 * std::log10 (diff / ref + 1e-12) < -30, "block size 512 vs 37: " + juce::String (10 * std::log10 (diff / ref + 1e-12), 1) + " dB apart");
    }
    if (argc > 2)
    {   // where the CPU goes: everything on, then one stage off at a time
        auto timeIt = [&] (const char* what, const char* off, bool live)
        {
            SpotlightProcessor p; p.loadPreset (1); p.setParam ("amount", 100); if (off[0]) p.setParam (off, -100); p.setParam ("live", live ? 1.0f : 0.0f);
            double best = 1e9; for (int k = 0; k < 3; ++k) { const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (p, in, sr); best = std::min (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            std::printf ("%-22s %.2f %%\n", what, 100 * best / (1000.0 * n / sr));
        };
        timeIt ("all on", "", false); timeIt ("all on, LIVE", "", true);
        for (int s2 = 0; s2 < spot::kStages; ++s2) timeIt ((juce::String ("without ") + SpotlightProcessor::stageName (s2)).toRawUTF8(), SpotlightProcessor::trimId (s2), false);
        { SpotlightProcessor p; p.setParam ("amount", 0); const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (p, in, sr); std::printf ("%-22s %.2f %%\n", "knob at 0", 100 * (juce::Time::getMillisecondCounterHiRes() - t0) / (1000.0 * n / sr)); }
        return 0;
    }
    {   // bypass keeps the timing; a mono track works; a voice that is out of phase between left and right is still processed
        SpotlightProcessor p; p.setParam ("amount", 80); p.prepareToPlay (sr, 512); juce::AudioBuffer<float> b; b.makeCopyOf (in); juce::MidiBuffer m; const int lat = p.getLatencySamples();
        for (int s = 0; s < n; s += 512) { juce::AudioBuffer<float> blk (b.getArrayOfWritePointers(), 2, s, juce::jmin (512, n - s)); p.processBlockBypassed (blk, m); }
        double worst = 0; for (int i = lat; i < n; ++i) worst = std::max (worst, (double) std::abs (b.getSample (0, i) - in.getSample (0, i - lat)));
        check (worst < 1e-6, "host bypass: the dry voice, delayed by the reported latency");
        SpotlightProcessor q; q.setParam ("amount", 80); auto lay = q.getBusesLayout(); lay.inputBuses.getReference (0) = juce::AudioChannelSet::mono(); lay.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        const bool okLay = q.setBusesLayout (lay); q.prepareToPlay (sr, 512); juce::AudioBuffer<float> mb (1, n); mb.copyFrom (0, 0, in, 0, 0, n); bool finite = true;
        for (int s = 0; s < n; s += 512) { juce::AudioBuffer<float> blk (mb.getArrayOfWritePointers(), 1, s, juce::jmin (512, n - s)); q.processBlock (blk, m); }
        for (int i = 0; i < n; ++i) if (! std::isfinite (mb.getSample (0, i))) finite = false;
        check (okLay && finite && std::abs (rmsDb (mb, (int) (4 * sr), n) - rmsDb (in, (int) (4 * sr), n)) < 4, "mono track: runs, level " + juce::String (rmsDb (mb, (int) (4 * sr), n) - rmsDb (in, (int) (4 * sr), n), 1) + " dB against the input");
        juce::AudioBuffer<float> anti; anti.makeCopyOf (in); anti.applyGain (1, 0, n, -1.0f); SpotlightProcessor r; r.loadPreset (5); r.setParam ("amount", 80); auto oa = run (r, anti, sr);
        check (std::abs (rmsDb (oa, (int) (4 * sr), n) - rmsDb (in, (int) (4 * sr), n)) < 4, "left and right out of phase: still processed (level " + juce::String (rmsDb (oa, (int) (4 * sr), n) - rmsDb (in, (int) (4 * sr), n), 1) + " dB against the input)");
    }
    {   // hear what is removed: with the knob at 0 nothing is removed, so it is silent; the latency doesn't change; and it is not saved
        SpotlightProcessor p; p.setParam ("amount", 80); p.listen = 1; auto o1 = run (p, in, sr); const int lat = p.getLatencySamples();
        SpotlightProcessor q; q.setParam ("amount", 80); auto o2 = run (q, in, sr);
        juce::MemoryBlock mb; p.getStateInformation (mb); SpotlightProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize());
        check (lat == q.getLatencySamples() && r.listen.load() == 0 && rmsDb (o1, (int) (4 * sr), n) < rmsDb (o2, (int) (4 * sr), n) - 6, "hear what is removed: quieter than the voice (" + juce::String (rmsDb (o1, (int) (4 * sr), n) - rmsDb (o2, (int) (4 * sr), n), 1) + " dB with its 12 dB boost), same latency, not saved");
    }
    {   // the delay is made of RECALL's passes: every style runs, sounds different, costs no latency, and leaves nothing behind when the voice has gone
        static const char* nm[] = { "Clean", "Studio", "Loop", "Bucket", "Ensemble", "Rack", "Dust", "Diffuse" };
        juce::AudioBuffer<float> x (2, (int) (30 * sr)); x.clear(); for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, in, c, 0, juce::jmin (n, (int) (7 * sr)));   // 7 s of singing, then 23 s of nothing
        juce::AudioBuffer<float> first; int lat0 = -1; juce::String leak, same, lats; double worstTail = -200, least = 0;
        for (int st = 0; st < 8; ++st)
        {
            SpotlightProcessor p; p.loadPreset ("FAR-BACK AD-LIB"); p.setParam ("amount", 100); p.setParam ("dstyle", (float) st); auto o = run (p, x, sr);
            if (st == 0) { first.makeCopyOf (o); lat0 = p.getLatencySamples(); } else if (p.getLatencySamples() != lat0) lats << nm[st] << " ";
            bool finite = true; for (int i = 0; i < o.getNumSamples(); ++i) finite = finite && std::isfinite (o.getSample (0, i)) && std::isfinite (o.getSample (1, i));
            const double tail = juce::jmax (rmsDb (o, (int) (27 * sr), (int) (30 * sr)), -200.0); worstTail = juce::jmax (worstTail, tail); if (! finite || tail > -100) leak << nm[st] << " " << juce::String (tail, 0) << "  ";
            if (st > 0) { double e = 0, r = 0; for (int i = (int) (7.2 * sr); i < (int) (9 * sr); ++i) { const double d = o.getSample (0, i) - first.getSample (0, i); e += d * d; r += first.getSample (0, i) * first.getSample (0, i); }
                          const double rel = 10 * std::log10 (e / (r + 1e-20) + 1e-20); if (st == 1 || rel < least) least = rel; if (rel < -20) same << nm[st] << " " << juce::String (rel, 0) << "  "; }
        }
        check (leak.isEmpty(), "delay, all eight styles: silent 20 s after the voice has gone (loudest " + juce::String (worstTail, 0) + " dBFS) " + leak);
        check (same.isEmpty() && lats.isEmpty(), "delay styles: each one's echoes differ from CLEAN's (the closest is " + juce::String (least, 0) + " dB apart), and none changes the latency " + same + lats);
        SpotlightProcessor q; q.loadPreset ("CLOUD AND HAZE"); const bool a = (int) q.param ("dstyle") == 7; q.loadPreset ("GLASS TOP LINE"); const bool b = (int) q.param ("dstyle") == 0;
        juce::MemoryBlock mb; q.setParam ("dstyle", 3); q.getStateInformation (mb); SpotlightProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize());
        check (a && b && (int) r.param ("dstyle") == 3, "a preset sets its delay style, and the style is saved with the project");
    }
    {   // a fresh plugin and playback that starts in the middle of a note: no click. (1.0.0 turned the first milliseconds up by
        // up to 50 dB while it was still finding the level: a burst at full scale, then half a second held down.)
        juce::AudioBuffer<float> x (2, (int) (3 * sr)); for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, in, c, (int) (0.65 * sr), x.getNumSamples());   // (the test voice is mid-note at 0.65 s, with no S sound in the next 0.4 s)
        juce::String bad; double worst = 0, w1 = 0;
        for (auto* name : { "MODERN TAPE + REAL ROOM", "MODERN POP AIR", "UPFRONT RAP", "HARD TUNE MELODIC", "GARAGE SCREAM", "BROADCAST VOICE" })
        {
            SpotlightProcessor p; p.loadPreset (name); p.setParam ("amount", 60); p.prepareToPlay (sr, 512); juce::MidiBuffer m; double jump[2] = {}, lvl[2] = {};
            for (int pass = 0; pass < 2; ++pass)
            {
                juce::AudioBuffer<float> b; b.makeCopyOf (x); for (int s = 0; s < b.getNumSamples(); s += 512) { juce::AudioBuffer<float> blk (b.getArrayOfWritePointers(), 2, s, juce::jmin (512, b.getNumSamples() - s)); p.processBlock (blk, m); }
                float prev = 0; for (int i = 0; i < (int) (0.3 * sr); ++i) { const float v = b.getSample (0, i); jump[pass] = juce::jmax (jump[pass], (double) std::abs (v - prev)); prev = v; }
                lvl[pass] = rmsDb (b, (int) (0.05 * sr), (int) (0.3 * sr));
                if (pass == 0) { juce::AudioBuffer<float> z (2, 512); for (int s = 0; s < (int) (3 * sr); s += 512) { z.clear(); p.processBlock (z, m); } }
            }
            if (jump[0] > worst) { worst = jump[0]; w1 = jump[1]; }
            if (jump[0] > 1.6 * jump[1] + 0.005 || std::abs (lvl[0] - lvl[1]) > 4.0) bad << name << " " << juce::String (jump[0], 3) << " / " << juce::String (jump[1], 3) << ", " << juce::String (lvl[0] - lvl[1], 1) << " dB  ";
        }
        check (bad.isEmpty(), "first play of a fresh plugin, starting mid-note: no click (largest step " + juce::String (worst, 3) + ", " + juce::String (w1, 3) + " on the second play), and the first 0.3 s within 4 dB of the second play " + bad);
    }
    {   // DELAY LEVEL: the echoes on their own. Off = none; it brings a delay in on a preset without one; a preset sets its own
        juce::AudioBuffer<float> x (2, (int) (12 * sr)); x.clear(); for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, in, c, 0, juce::jmin (n, (int) (7 * sr)));
        auto tail = [&] (const char* preset, float level, int style) { SpotlightProcessor p; p.loadPreset (preset); p.setParam ("amount", 100); if (level >= 0) p.setParam ("dlevel", level); if (style >= 0) { p.setParam ("dstyle", (float) style); p.setParam ("dtime", 4); } auto o = run (p, x, sr); const int lat = p.getLatencySamples(); return rmsDb (o, (int) (7.45 * sr) + lat, (int) (7.9 * sr) + lat); };   // (the window follows the reported latency)
        SpotlightProcessor q; q.loadPreset ("FAR-BACK AD-LIB"); const bool set = std::abs (q.param ("dlevel") - 80) < 0.5f; q.loadPreset ("HARD AND DRY"); const bool none = q.param ("dlevel") < 0.5f;
        const double dry = tail ("HARD AND DRY", -1, -1), with = tail ("HARD AND DRY", 100, 0), a80 = tail ("FAR-BACK AD-LIB", -1, -1), a0 = tail ("FAR-BACK AD-LIB", 0, -1), a150 = tail ("FAR-BACK AD-LIB", 150, -1);
        check (set && none && with > dry + 10 && a0 < a80 - 3 && a150 > a80 + 1.5,
               "DELAY LEVEL: a preset sets it (80 % / off); on HARD AND DRY it brings echoes in (" + juce::String (dry, 0) + " to " + juce::String (with, 0) + " dBFS after the last word); on FAR-BACK AD-LIB off / 80 / 150 % give " + juce::String (a0, 0) + " / " + juce::String (a80, 0) + " / " + juce::String (a150, 0) + " dBFS");
    }
    {   // PEAK readout: 0 with the knob at 0; on the test voice with every stage, a finite reading, LIVE (minimum-phase low cut) and not
        SpotlightProcessor z; z.setParam ("amount", 0); run (z, in, sr); const bool zok = z.meters().peakOk.load(); const float zd = z.meters().peakDb.load();
        SpotlightProcessor a; a.loadPreset (1); a.setParam ("amount", 100); run (a, in, sr); const float ad = a.meters().peakDb.load();
        SpotlightProcessor b; b.loadPreset (1); b.setParam ("amount", 100); b.setParam ("live", 1); run (b, in, sr); const float bd = b.meters().peakDb.load();
        check (zok && std::abs (zd) < 0.05f && a.meters().peakOk.load() && std::isfinite (ad) && std::isfinite (bd),
               "PEAK readout: " + juce::String (zd, 2) + " dB with the knob at 0; the first preset at 100 reads " + juce::String (ad, 2) + " dB, in LIVE " + juce::String (bd, 2) + " dB");
    }
    {   // 7. CPU
        SpotlightProcessor p; p.loadPreset (1); p.setParam ("amount", 100); const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (p, in, sr);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0; std::printf ("cpu: %.1f %% of one core (all stages on, 48 kHz)\n", 100 * ms / (1000.0 * n / sr));
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails);
    return fails ? 1 : 0;
}
