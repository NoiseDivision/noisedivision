// PluginTest: ALLOY as a host sees it (1.1: FIND with VERDICT's analysis, ring notches, the guards).
// Prints one line per check; exit code 0 only if all hold. Build: cmake -DALLOY_TESTS=ON, target PluginTest.
#include "PluginEditor.h"
#include "Material.h"
using namespace material;

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; std::fflush (stdout); }
static void setP (AlloyProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static float getP (AlloyProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
static double peakOf (const std::vector<float>& x, size_t a = 0, size_t b = 0) { if (b == 0) b = x.size(); double m = 0; for (size_t i = a; i < b; ++i) m = std::max (m, (double) std::abs (x[i])); return m; }

// plays L and R through the plugin; returns both outputs
struct Out { std::vector<float> l, r; };
static Out play (AlloyProcessor& p, const std::vector<float>& L, const std::vector<float>& R, int block = 512)
{
    Out o; o.l.resize (L.size()); o.r.resize (L.size()); juce::MidiBuffer m; juce::AudioBuffer<float> buf (2, block);
    for (size_t i = 0; i < L.size(); i += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, L.size() - i); buf.setSize (2, n, false, false, true);
        for (int k = 0; k < n; ++k) { buf.setSample (0, k, L[i + (size_t) k]); buf.setSample (1, k, R[i + (size_t) k]); }
        p.processBlock (buf, m);
        for (int k = 0; k < n; ++k) { o.l[i + (size_t) k] = buf.getSample (0, k); o.r[i + (size_t) k] = buf.getSample (1, k); }
    }
    return o;
}
static Out play (AlloyProcessor& p, const std::vector<float>& x, int block = 512) { return play (p, x, x, block); }

// the level within +-2 % of hz (dB), from an averaged spectrum (Hann, 16384), from sample `from`
static double bandDb (const std::vector<float>& x, double hz, size_t from = 0, double sr = 48000.0)
{
    static verdict::FFT fft; const int N = 16384; if (fft.n != N) fft.init (N); std::vector<std::complex<float>> b ((size_t) N); double s = 0; int frames = 0;
    const int k0 = std::max (1, (int) std::floor (hz * 0.98 * N / sr)), k1 = std::min (N / 2 - 1, (int) std::ceil (hz * 1.02 * N / sr));
    for (size_t at = from; at + (size_t) N <= x.size(); at += (size_t) N / 2, ++frames)
    {
        for (int i = 0; i < N; ++i) b[(size_t) i] = { x[at + (size_t) i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N)), 0.0f };
        fft.run (b); for (int k = k0; k <= k1; ++k) s += std::norm (b[(size_t) k]);
    }
    return 10 * std::log10 (s / std::max (1, frames) + 1e-20);
}
static std::vector<float> sine (double hz, double secs, float amp, double sr = 48000.0)
{ std::vector<float> x ((size_t) (secs * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = amp * (float) std::sin (6.283185307179586 * hz * (double) i / sr); return x; }
static std::vector<float> noise (double secs, float amp, unsigned seed = 7)
{ std::mt19937 g (seed); std::normal_distribution<float> d (0.0f, amp); std::vector<float> x ((size_t) (secs * 48000.0)); for (auto& v : x) v = d (g); return x; }
static void notch (AlloyProcessor& p, int k, float f, float g, float q, bool ring, bool on = true)
{ const juce::String i (k); setP (p, "n" + i + "f", f); setP (p, "n" + i + "g", g); setP (p, "n" + i + "q", q); setP (p, "n" + i + "ring", ring ? 1.0f : 0.0f); setP (p, "n" + i + "on", on ? 1.0f : 0.0f); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;

    {   // ---- a new ALLOY
        AlloyProcessor p; p.prepareToPlay (sr, 512);
        check (getP (p, "peakGuard") > 0.5f && getP (p, "lowGuard") > 0.5f, "a new ALLOY has PEAK GUARD and LOW GUARD on");
        bool ringOff = true; for (int k = 1; k <= 4; ++k) ringOff = ringOff && getP (p, "n" + juce::String (k) + "ring") < 0.5f;
        check (ringOff, "notches are static unless asked (ring off by default)");
    }
    {   // ---- a project from ALLOY 1.0: no guard or ring parameters in its state
        AlloyProcessor a; a.prepareToPlay (sr, 512); setP (a, "hmGain", 6.0f); notch (a, 1, 2000, -9, 10, false);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        for (auto id : { "peakGuard", "lowGuard", "n1ring", "n2ring", "n3ring", "n4ring" })
            if (auto* e = xml->getChildByAttribute ("id", id)) xml->removeChildElement (e, true);
        for (auto id : { "guardIn", "guardOut", "guardTrim" }) xml->removeAttribute (id);
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        AlloyProcessor b; b.prepareToPlay (sr, 512); b.setStateInformation (old.getData(), (int) old.getSize());
        check (getP (b, "peakGuard") < 0.5f && getP (b, "lowGuard") < 0.5f, "a 1.0 project opens with both guards off (it sounds as it did)");
        check (getP (b, "n1ring") < 0.5f && std::abs (getP (b, "n1g") + 9.0f) < 0.01f && std::abs (getP (b, "hmGain") - 6.0f) < 0.01f, "its notch stays static and its settings are kept");
    }

    // ---- FIND: VERDICT's analysis, heard through the plugin
    Case c; int passing = 0;
    for (unsigned seed = 11; seed < 60; ++seed)
    {
        c = make (seed, 2, 60.0, 3); verdict::Analyzer a; a.prepare (sr, 62); a.setPosition (0); a.push (c.x.data(), (int) c.x.size());
        passing = 0; for (auto& e : a.verdict (AlloyProcessor::findSettings())) passing += e.confidence >= (float) verdict::lineFor (e.freq, 0.75);
        if (passing >= 2) break;
    }
    check (passing >= 2, "a generated song with at least two sure resonances (direct analysis: " + juce::String (passing) + ")");
    verdict::Analyzer direct; direct.prepare (sr, 62); direct.setPosition (0); direct.push (c.x.data(), (int) c.x.size());
    const auto want = direct.verdict (AlloyProcessor::findSettings());
    {
        AlloyProcessor p; p.prepareToPlay (sr, 512);
        check (p.exhibits().empty(), "no marks before FIND");
        p.setFinding (true); juce::Thread::sleep (100);
        std::vector<float> in (c.x); for (auto& v : in) v *= 0.5f;           // (FIND does not depend on the level)
        for (size_t i = 0; i < in.size(); i += 48000)
        {   // in one-second pieces, at no more than the FIND thread can take
            std::vector<float> piece (in.begin() + (long) i, in.begin() + (long) std::min (in.size(), i + 48000)); play (p, piece);
            juce::Thread::sleep (30);
        }
        p.findNow(); const auto got = p.exhibits();
        int match = 0;
        int shown = 0;
        for (auto& w : want)
        {
            bool showable = w.confidence >= Analyzer::kShowFrom; for (auto& g : got) if (std::abs (1200 * std::log2 (g.freq / w.freq)) < 30 && g.confidence >= Analyzer::kShowFrom) showable = true;
            if (! showable) continue;      // (the faint ones below 30 % are never shown, and wobble with the level)
            ++shown;
            bool m = false; for (auto& g : got) if (std::abs (1200 * std::log2 (g.freq / w.freq)) < 30 && std::abs (g.confidence - w.confidence) < 0.12f) { m = true; break; }
            match += m; if (! m) std::printf ("      not matched: %.1f Hz %.0f %%\n", w.freq, w.confidence * 100);
        }

        check (shown > 0 && match == shown, "heard through ALLOY at half the level in 512-sample blocks: the finds it shows have the same frequencies and confidences (within 12 points) as the direct analysis (" + juce::String (match) + " of " + juce::String (shown) + ")");
        check (std::abs (p.secondsHeard() - 60.0f) < 2.0f || p.secondsHeard() > 30.0f, "FIND counts what it heard (" + juce::String (p.secondsHeard(), 1) + " s)");
        auto marks = Analyzer::pickMarks (got); bool sorted = true, above = true;
        for (size_t i = 0; i < marks.size(); ++i) { above = above && marks[i].confidence >= Analyzer::kShowFrom; if (i > 0) sorted = sorted && marks[i].confidence <= marks[i - 1].confidence; }
        check ((int) marks.size() <= Analyzer::kMaxMarks && sorted && above && ! marks.empty(), "the window shows up to 6, surest first, none below 30 % (" + juce::String ((int) marks.size()) + ")");
        // the marks stay: a quiet minute later they are all still there
        play (p, std::vector<float> ((size_t) (10 * sr), 0.0f)); juce::Thread::sleep (300);
        check (p.exhibits().size() == got.size(), "the marks stay while FIND is on (silence does not clear them)");
        p.setFinding (false); check (p.exhibits().empty(), "FIND off clears them");
        // silence is not heard
        p.setFinding (true); juce::Thread::sleep (100); play (p, std::vector<float> ((size_t) (5 * sr), 0.0f)); juce::Thread::sleep (200);
        check (p.secondsHeard() < 0.5f, "silence is not counted as heard");
        p.setFinding (false);
        // a window on a listening ALLOY
        p.setFinding (true);
        { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); check (ed != nullptr, "the window opens while FIND listens"); }
        p.setFinding (false);
    }

    // ---- ring notches: they cut when their frequency rings, and leave it alone otherwise
    {
        const double f0 = 2000.0;
        // (a) a ring: noise with short bursts of a tone at f0 that ring on (a decaying sine every 400 ms)
        std::vector<float> ringing = noise (12.0, 0.03f);
        for (size_t at = 0; at < ringing.size(); at += (size_t) (0.4 * sr))
            for (size_t i = 0; i < (size_t) (0.3 * sr) && at + i < ringing.size(); ++i)
                ringing[at + i] += 0.25f * (float) std::exp (-(double) i / (0.08 * sr)) * (float) std::sin (6.283185307179586 * f0 * (double) i / sr);
        // (b) nothing rings: plain noise
        const std::vector<float> flat = noise (12.0, 0.05f, 3);
        auto measure = [&] (const std::vector<float>& x, bool ring, bool on)
        {
            AlloyProcessor p; p.prepareToPlay (sr, 512); setP (p, "peakGuard", 0); setP (p, "lowGuard", 0);
            notch (p, 1, (float) f0, -10.0f, 12.0f, ring, on);
            const auto y = play (p, x); return bandDb (y.l, f0, (size_t) (2 * sr));
        };
        const double rOff = measure (ringing, true, false), rRing = measure (ringing, true, true), rStatic = measure (ringing, false, true);
        const double fOff = measure (flat, true, false), fRing = measure (flat, true, true), fStatic = measure (flat, false, true);
        check (rOff - rRing > 3.0, "a ring notch cuts a frequency that rings (" + juce::String (rOff - rRing, 1) + " dB at 2 kHz)");
        check (fOff - fRing < 1.0, "and leaves it alone where nothing rings (" + juce::String (fOff - fRing, 2) + " dB on plain noise)");
        check (fOff - fStatic > 6.0, "a static notch cuts both, as before (" + juce::String (fOff - fStatic, 1) + " dB on plain noise)");
        juce::ignoreUnused (rStatic);
        // a boost marked ring stays a static boost
        AlloyProcessor p; p.prepareToPlay (sr, 512); setP (p, "peakGuard", 0); notch (p, 1, (float) f0, 6.0f, 8.0f, true);
        const double up = bandDb (play (p, flat).l, f0, (size_t) (2 * sr)) - fOff;
        check (std::abs (up - 6.0) < 1.0, "a boost is always static (+" + juce::String (up, 1) + " dB)");
        // what the window reads: how deep it cuts right now
        AlloyProcessor q; q.prepareToPlay (sr, 512); notch (q, 1, (float) f0, -10.0f, 12.0f, true);
        play (q, ringing); const float now = q.engine.ringNowDb[0].load();
        check (now >= 0.0f && now <= 10.01f, "the engine reports the ring notch's depth for the window (" + juce::String (now, 1) + " dB now)");
    }

    // ---- PEAK GUARD
    {
        const auto x = noise (8.0, 0.1f, 11);
        auto run = [&] (bool guard)
        {
            AlloyProcessor p; p.prepareToPlay (sr, 512); setP (p, "peakGuard", guard ? 1.0f : 0.0f);
            setP (p, "hmGain", 12.0f); setP (p, "hmFreq", 3000.0f);
            auto y = play (p, x); return std::make_pair (peakOf (y.l, (size_t) (2 * sr)), p.engine.guardTrimDb());
        };
        const double inPk = peakOf (x, (size_t) (2 * sr)), allIn = peakOf (x);
        const auto off = run (false), on = run (true);
        check (off.first > inPk * 1.2, "with +12 dB at 3 kHz the peaks rise without the guard (" + juce::String (juce::Decibels::gainToDecibels (off.first / inPk), 1) + " dB)");
        check (on.first <= allIn * 1.01, "PEAK GUARD keeps them at the input's (" + juce::String (juce::Decibels::gainToDecibels (on.first / allIn), 2) + " dB, trim " + juce::String (on.second, 1) + " dB)");
        // it is a trim, not a limiter: the output is the unguarded output times one gain
        AlloyProcessor a; a.prepareToPlay (sr, 512); setP (a, "peakGuard", 0); setP (a, "hmGain", 12.0f);
        AlloyProcessor b; b.prepareToPlay (sr, 512); setP (b, "peakGuard", 1); setP (b, "hmGain", 12.0f);
        const auto ya = play (a, x), yb = play (b, x); double lo = 1e9, hi = 0;
        for (size_t i = (size_t) (6 * sr); i < ya.l.size(); ++i) if (std::abs (ya.l[i]) > 0.05f) { const double r = yb.l[i] / ya.l[i]; lo = std::min (lo, r); hi = std::max (hi, r); }
        check (hi > 0 && hi / lo < 1.012, "a trim, not a limiter: the waveform is the same, turned down by one slow gain (it moves only when a new loudest peak comes: spread in the last 2 s " + juce::String (juce::Decibels::gainToDecibels (hi / lo), 4) + " dB)");
        // state: what it learned comes back with the project
        juce::MemoryBlock mb; b.getStateInformation (mb);
        AlloyProcessor c2; c2.prepareToPlay (sr, 512); c2.setStateInformation (mb.getData(), (int) mb.getSize()); play (c2, std::vector<float> (512, 0.0f));
        check (std::abs (c2.engine.guardTrimDb() - b.engine.guardTrimDb()) < 0.01f, "a reopened project starts with the trim it had (" + juce::String (c2.engine.guardTrimDb(), 2) + " dB)");
        // a cut needs no guard
        AlloyProcessor d; d.prepareToPlay (sr, 512); setP (d, "peakGuard", 1); setP (d, "hmGain", -6.0f); play (d, x);
        check (d.engine.guardTrimDb() > -0.6f, "after a cut it does next to nothing (" + juce::String (d.engine.guardTrimDb(), 2) + " dB)");
    }

    // ---- LOW GUARD
    {
        // LIN below 150 Hz: no linear-phase FIR (no delay, no pre-ringing)
        AlloyProcessor a; a.prepareToPlay (sr, 512); setP (a, "lowGuard", 0); setP (a, "lowBoost", 6.0f); setP (a, "lin0", 1); a.updateFirNow(); play (a, noise (0.5, 0.05f));
        AlloyProcessor b; b.prepareToPlay (sr, 512); setP (b, "lowGuard", 1); setP (b, "lowBoost", 6.0f); setP (b, "lin0", 1); b.updateFirNow(); play (b, noise (0.5, 0.05f));
        check (a.engine.latency() > b.engine.latency() && ! b.engine.linearActive(), "LOW set to LIN: with LOW GUARD it stays minimum phase (latency " + juce::String (b.engine.latency()) + " instead of " + juce::String (a.engine.latency()) + ")");
        AlloyProcessor c3; c3.prepareToPlay (sr, 512); setP (c3, "lowGuard", 1); setP (c3, "hmGain", 6.0f); setP (c3, "lin2", 1); c3.updateFirNow(); play (c3, noise (0.5, 0.05f));
        check (c3.engine.linearActive(), "HIGH MID can still be LIN");
        // SIDE below 150 Hz: a boost there is held, a cut still works (it makes the low end more mono)
        const auto lo = sine (60.0, 4.0, 0.3f); std::vector<float> neg (lo); for (auto& v : neg) v = -v;      // bass on the sides only
        auto sideLevel = [&] (bool guard, const char* knob)
        {
            AlloyProcessor p; p.prepareToPlay (sr, 512); setP (p, "lowGuard", guard ? 1.0f : 0.0f); setP (p, "peakGuard", 0);
            setP (p, "lowFreq", 2); setP (p, knob, 8.0f); setP (p, "ms0", 2);            // LOW on SIDE
            const auto y = play (p, lo, neg); return juce::Decibels::gainToDecibels (peakOf (y.l, (size_t) sr) / peakOf (lo, (size_t) sr), -120.0);
        };
        const double boostOff = sideLevel (false, "lowBoost"), boostOn = sideLevel (true, "lowBoost"), cutOn = sideLevel (true, "lowAtten"), cutOff = sideLevel (false, "lowAtten");
        check (boostOff > 3.0 && std::abs (boostOn) < 0.3, "LOW on SIDE: a bass boost on the sides is held with LOW GUARD (" + juce::String (boostOn, 2) + " dB, " + juce::String (boostOff, 1) + " dB without)");
        check (cutOn < -3.0 && std::abs (cutOn - cutOff) < 0.01, "and a SIDE cut still works, the same as without the guard (" + juce::String (cutOn, 1) + " dB)");
        {   // MID moves are left alone
            AlloyProcessor a2; a2.prepareToPlay (sr, 512); setP (a2, "lowGuard", 0); setP (a2, "peakGuard", 0); setP (a2, "lowBoost", 6.0f); setP (a2, "ms0", 1);
            AlloyProcessor b2; b2.prepareToPlay (sr, 512); setP (b2, "lowGuard", 1); setP (b2, "peakGuard", 0); setP (b2, "lowBoost", 6.0f); setP (b2, "ms0", 1);
            const auto ya = play (a2, lo, neg), yb = play (b2, lo, neg); bool same = true; for (size_t i = 0; i < ya.l.size(); ++i) same = same && ya.l[i] == yb.l[i] && ya.r[i] == yb.r[i];
            check (same, "LOW on MID: the guard changes nothing (bit for bit)");
        }
        // notches below 150 Hz: wide and shallow
        AlloyProcessor n1; n1.prepareToPlay (sr, 512); setP (n1, "peakGuard", 0); setP (n1, "lowGuard", 1); notch (n1, 1, 60.0f, -20.0f, 20.0f, false);
        AlloyProcessor n0; n0.prepareToPlay (sr, 512); setP (n0, "peakGuard", 0); setP (n0, "lowGuard", 0);
        const double depth = juce::Decibels::gainToDecibels (peakOf (play (n0, lo).l, (size_t) sr) / peakOf (play (n1, lo).l, (size_t) sr));
        check (depth <= 4.1 && depth > 3.0, "a -20 dB notch at 60 Hz takes 4 dB with LOW GUARD (" + juce::String (depth, 2) + " dB)");
        const auto s = al::guarded ([] { al::Settings x; x.lowGuard = true; for (int k = 0; k < 3; ++k) x.notch[(size_t) k] = { true, 50.0f + 30.0f * (float) k, -4.0f, 20.0f }; return x; }());
        double total = 0; for (auto& n : s.notch) if (n.on) total -= n.gain;
        check (total <= 6.01 && s.notch[0].q <= 8.0f, "three low cuts take 6 dB together at most, Q 8 at most (" + juce::String (total, 2) + " dB)");
        // nothing changes above 150 Hz
        al::Settings hi; hi.lowGuard = true; hi.lmFreq = 400; hi.lmGain = 6; hi.band[1].lin = true; hi.band[1].target = al::SideOnly; hi.notch[0] = { true, 3000.0f, -20.0f, 20.0f };
        const auto hg = al::guarded (hi);
        check (hg.band[1].lin && hg.band[1].target == al::SideOnly && hg.lmGain == 6.0f && hg.notch[0].gain == -20.0f && hg.notch[0].q == 20.0f, "above 150 Hz the guard changes nothing");
    }

    {   // ---- the presets: none relies on what LOW GUARD holds
        AlloyProcessor p; p.prepareToPlay (sr, 512); int held = 0, n = 0;
        for (auto& name : PresetManager::getFactoryNames())
        {
            p.presets.load (name); ++n; const auto st = p.currentSettings(), g = al::guarded (st);
            bool same = st.lowBoost == g.lowBoost && st.lmGain == g.lmGain;
            for (int b = 0; b < al::kBands; ++b) same = same && st.band[(size_t) b].lin == g.band[(size_t) b].lin;
            for (int k = 0; k < al::kNotches; ++k) same = same && st.notch[(size_t) k].gain == g.notch[(size_t) k].gain && st.notch[(size_t) k].q == g.notch[(size_t) k].q;
            if (! same) { ++held; std::printf ("      held: %s\n", name.toRawUTF8()); }
        }
        check (n >= 45 && held == 0, "all " + juce::String (n) + " presets sound as designed with LOW GUARD on (" + juce::String (held) + " held)");
    }

    // ---- fuzz: odd blocks, odd rates, everything on; never a NaN, never silence forever
    {
        bool fine = true;
        for (double rate : { 44100.0, 96000.0 })
            for (int block : { 1, 17, 512, 2048 })
            {
                AlloyProcessor p; p.prepareToPlay (rate, block); setP (p, "hmGain", 9.0f); setP (p, "lowBoost", 7.0f); setP (p, "lin0", 1); setP (p, "dyn1", 1);
                notch (p, 1, 3000.0f, -12.0f, 24.0f, true); notch (p, 2, 80.0f, -12.0f, 24.0f, true); notch (p, 3, 15000.0f, -12.0f, 24.0f, true);
                p.setFinding (true); p.updateFirNow();
                const auto y = play (p, noise (1.0, 0.2f, (unsigned) block), block);
                for (float v : y.l) if (! std::isfinite (v) || std::abs (v) > 8.0f) { fine = false; break; }
                p.setFinding (false);
            }
        check (fine, "odd blocks and rates with ring notches, guards and FIND: always finite and bounded");
    }

    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
